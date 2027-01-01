#include "fetch.h"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>

#include <mbedtls/ssl.h>
#include <psa/crypto.h>

#include "names.h"

namespace chancla {

// Text with one certificate after another. One that cannot be read is left out, the others stay.
int readCertificates(const unsigned char* text, size_t size, mbedtls_x509_crt& to) {
    static constexpr char first[] = "-----BEGIN CERTIFICATE-----", last[] = "-----END CERTIFICATE-----";
    int count = 0;
    const std::string_view all(reinterpret_cast<const char*>(text), size);
    std::vector<uint8_t> bytes;
    for (size_t at = 0; (at = all.find(first, at)) != std::string_view::npos;) {
        at += sizeof first - 1;
        const size_t end = all.find(last, at);
        if (end == std::string_view::npos) break;
        bytes.clear();
        uint32_t bits = 0;
        int have = 0;
        for (const char c : all.substr(at, end - at)) {
            const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (v < 0) continue;
            bits = bits << 6 | static_cast<uint32_t>(v), have += 6;
            if (have >= 8) have -= 8, bytes.push_back(static_cast<uint8_t>(bits >> have));
        }
        count += mbedtls_x509_crt_parse_der(&to, bytes.data(), bytes.size()) == 0;
        at = end;
    }
    return count;
}

namespace {

uint64_t clockMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000 + static_cast<uint64_t>(t.tv_nsec) / 1000000;
}

// Something went wrong, and this is what. Nothing in here throws, so it is handed up.
struct Failure {
    Trouble trouble;
    std::string detail;
};
using Maybe = std::optional<Failure>; // nothing: it went well

std::string number(int error) {
    char text[16];
    snprintf(text, sizeof text, "%s0x%x", error < 0 ? "-" : "", static_cast<unsigned>(error < 0 ? -error : error));
    return text;
}

// A connection that never waits longer than it should, neither for one piece nor for all of it.
class Line {
public:
    static constexpr int longestSilence = 15000;
    Line(uint64_t until, const std::atomic<bool>& stop) : until_(until), stop_(stop) {}
    ~Line() { if (socket_ >= 0) close(socket_); }
    Line(const Line&) = delete;

    bool open(in_addr address, uint16_t port) {
        sockaddr_in to = {};
        to.sin_family = AF_INET, to.sin_addr = address, to.sin_port = htons(port);
        socket_ = socket(AF_INET, SOCK_STREAM, 0);
        if (socket_ < 0 || fcntl(socket_, F_SETFL, fcntl(socket_, F_GETFL, 0) | O_NONBLOCK) != 0) return false;
        if (connect(socket_, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0) return true;
        if (errno != EINPROGRESS || !wait(POLLOUT, 10000)) return false;
        int error = 0;
        socklen_t size = sizeof error;
        return getsockopt(socket_, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && error == 0;
    }
    // How much went through. 0: the other side is done. Less than 0: it broke, or took too long.
    ssize_t give(const void* from, size_t size) {
        for (;;) {
            const ssize_t sent = send(socket_, from, size, 0);
            if (sent >= 0 || !isLater()) return sent;
            if (!wait(POLLOUT, longestSilence)) return -1;
        }
    }
    ssize_t take(void* to, size_t size, int patience = longestSilence) {
        for (;;) {
            const ssize_t got = recv(socket_, to, size, 0);
            if (got >= 0 || !isLater()) return got;
            if (!wait(POLLIN, patience)) return -1;
        }
    }

private:
    static bool isLater() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
    bool wait(short what, int patience) {
        constexpr uint64_t glance = 200;
        for (const uint64_t last = std::min(until_, clockMs() + static_cast<uint64_t>(patience)); !stop_;) {
            const uint64_t now = clockMs();
            if (now >= last) return false;
            pollfd one = {.fd = socket_, .events = what, .revents = 0};
            if (const int n = poll(&one, 1, static_cast<int>(std::min(last - now, glance))); n > 0) return true;
            else if (n < 0 && errno != EINTR) return false;
        }
        return false;
    }
    uint64_t until_;
    const std::atomic<bool>& stop_;
    int socket_ = -1;
};

struct Address {
    std::string host, path;
};
std::optional<Address> split(const std::string& url) {
    constexpr const char* start = "https://";
    const size_t from = std::strlen(start), slash = url.find('/', from);
    if (url.compare(0, from, start) != 0 || slash == std::string::npos || url.size() > 4000) return std::nullopt;
    Address a = {url.substr(from, slash - from), url.substr(slash)};
    const auto isPlain = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '.'; };
    if (a.host.empty() || a.host.size() > 200 || !std::ranges::all_of(a.host, isPlain)) return std::nullopt; // no name, no port, no other tricks
    if (!std::ranges::all_of(a.path, [](char c) { return c > ' ' && c < 127; })) return std::nullopt;
    return a;
}

struct Stream {
    virtual ~Stream() = default;
    virtual int read(uint8_t* to, size_t size) = 0; // 0: properly over. Less than 0: broken off
};
struct Plain final : Stream {
    explicit Plain(Line& line) : line_(line) {}
    int read(uint8_t* to, size_t size) override { return static_cast<int>(line_.take(to, size, INT32_MAX)); }
    Line& line_;
};

// Mbed TLS with one connection. What it was given is given back in the end, whatever happened.
class Safe final : public Stream {
public:
    Safe() {
        mbedtls_ssl_init(&ssl_), mbedtls_ssl_config_init(&how_), mbedtls_x509_crt_init(&roots_);
    }
    ~Safe() override {
        mbedtls_ssl_free(&ssl_), mbedtls_ssl_config_free(&how_), mbedtls_x509_crt_free(&roots_);
    }
    Safe(const Safe&) = delete;

    Maybe open(Line& line, const std::string& host, const Trust& trust) {
        if (const int e = psa_crypto_init()) return Failure{Trouble::NotSafe, "crypto " + number(e)};
        if (readCertificates(trust.roots, trust.size, roots_) == 0) return Failure{Trouble::NotSafe, "no root certificates"};
        if (const int e = mbedtls_ssl_config_defaults(&how_, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return Failure{Trouble::NotSafe, "settings " + number(e)};
        mbedtls_ssl_conf_authmode(&how_, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&how_, &roots_, nullptr);
        mbedtls_ssl_conf_rng(&how_, [](void*, unsigned char* to, size_t size) { return psa_generate_random(to, size) == PSA_SUCCESS ? 0 : -1; }, nullptr);
        if (const int e = mbedtls_ssl_setup(&ssl_, &how_)) return Failure{Trouble::NotSafe, "setup " + number(e)};
        if (const int e = mbedtls_ssl_set_hostname(&ssl_, host.c_str())) return Failure{Trouble::NotSafe, "name " + number(e)};
        mbedtls_ssl_set_bio(&ssl_, &line, give, take, nullptr);
        int e;
        while ((e = mbedtls_ssl_handshake(&ssl_)) == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE || e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {}
        const uint32_t flaws = mbedtls_ssl_get_verify_result(&ssl_);
        if (e == 0 && flaws == 0) return std::nullopt;
        if (e == brokenLine) return Failure{Trouble::Cut, host + ": broke off while saying hello"};
        constexpr uint32_t days = MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE;
        const bool isOnlyTheDate = flaws != 0 && flaws != UINT32_MAX && (flaws & ~days) == 0;
        return Failure{isOnlyTheDate ? Trouble::Clock : Trouble::NotSafe, host + ": certificate not accepted, " + number(e) + ", flaws " + number(static_cast<int>(flaws))};
    }
    bool write(const std::string& text) {
        for (size_t at = 0; at < text.size();) {
            const int n = mbedtls_ssl_write(&ssl_, reinterpret_cast<const unsigned char*>(&text[at]), text.size() - at);
            if (n > 0) at += static_cast<size_t>(n);
            else if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        }
        return true;
    }
    int read(uint8_t* to, size_t size) override {
        for (;;) {
            const int n = mbedtls_ssl_read(&ssl_, to, size);
            if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE || n == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
            return n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? 0 : n == 0 ? -1 : n;
        }
    }

private:
    static constexpr int brokenLine = MBEDTLS_ERR_SSL_CONN_EOF;
    static int give(void* line, const unsigned char* from, size_t size) {
        const ssize_t n = static_cast<Line*>(line)->give(from, size);
        return n > 0 ? static_cast<int>(n) : brokenLine;
    }
    static int take(void* line, unsigned char* to, size_t size) {
        const ssize_t n = static_cast<Line*>(line)->take(to, size);
        return n > 0 ? static_cast<int>(n) : brokenLine;
    }
    mbedtls_ssl_context ssl_;
    mbedtls_ssl_config how_;
    mbedtls_x509_crt roots_;
};

std::string lowered(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::optional<size_t> numberIn(const std::string& s, int base) {
    size_t from = s.find_first_not_of(" \t"), v = 0, digits = 0;
    for (; from != std::string::npos && from < s.size(); from++, digits++) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(s[from])));
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
        if (d >= base) break;
        if (digits > 9) return std::nullopt;
        v = v * static_cast<size_t>(base) + static_cast<size_t>(d);
    }
    return digits ? std::optional(v) : std::nullopt;
}

// The answer as it comes in: the head, and then the body, in one of the three ways in which its length can be told.
class Reply {
public:
    explicit Reply(Stream& from) : from_(from) {}
    int status = 0;
    std::string movedTo;
    std::optional<size_t> length;
    bool isInPieces = false;

    Maybe head() {
        constexpr size_t most = 32 << 10;
        std::string line;
        size_t all = 0;
        for (bool isFirst = true;; isFirst = false) {
            if (!nextLine(line, most) || (all += line.size() + 2) > most) return Failure{Trouble::Cut, "the head of the answer broke off"};
            if (isFirst) {
                if (line.compare(0, 7, "HTTP/1.") != 0 || line.size() < 12) return Failure{Trouble::Refused, "the answer is not HTTP"};
                status = atoi(line.c_str() + 9);
                continue;
            }
            if (line.empty()) return std::nullopt;
            const size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            const std::string name = lowered(line.substr(0, colon)), value = line.substr(std::min(line.find_first_not_of(" \t", colon + 1), line.size()));
            if (name == "content-length") {
                length = numberIn(value, 10);
                if (!length) return Failure{Trouble::Refused, "a length that makes no sense"};
            }
            if (name == "transfer-encoding") isInPieces = lowered(value).find("chunked") != std::string::npos;
            if (name == "location") movedTo = value;
        }
    }
    Maybe body(std::vector<uint8_t>& to, size_t most, std::atomic<int>& percent) {
        const Failure tooLarge = {Trouble::Refused, "larger than it may be"};
        const auto broken = [&] { return Failure{Trouble::Cut, "broke off after " + std::to_string(to.size()) + " bytes" + (length ? " of " + std::to_string(*length) : "")}; };
        if (isInPieces) {
            std::string line;
            for (;;) {
                if (!nextLine(line, 256)) return broken();
                const auto size = numberIn(line, 16);
                if (!size) return broken();
                if (*size == 0) return std::nullopt;
                if (*size > most || to.size() + *size > most) return tooLarge;
                if (!exactly(to, *size, percent, 0)) return broken();
                if (!nextLine(line, 2) || !line.empty()) return broken();
            }
        }
        if (length) {
            if (*length > most) return tooLarge;
            return exactly(to, *length, percent, *length) ? std::nullopt : Maybe(broken());
        }
        for (;;) {
            if (at_ == have_ && !more()) return isOver_ ? std::nullopt : Maybe(broken());
            if (to.size() + have_ - at_ > most) return tooLarge;
            to.insert(to.end(), room_ + at_, room_ + have_), at_ = have_;
        }
    }

private:
    bool more() {
        const int n = from_.read(room_, sizeof room_);
        isOver_ = n == 0;
        at_ = 0, have_ = n > 0 ? static_cast<size_t>(n) : 0;
        return n > 0;
    }
    bool nextLine(std::string& line, size_t most) {
        line.clear();
        for (;;) {
            if (at_ == have_ && !more()) return false;
            const char c = static_cast<char>(room_[at_++]);
            if (c == '\n') {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }
            if (line.size() >= most) return false;
            line += c;
        }
    }
    bool exactly(std::vector<uint8_t>& to, size_t size, std::atomic<int>& percent, size_t whole) {
        while (size) {
            if (at_ == have_ && !more()) return false;
            const size_t part = std::min(size, have_ - at_);
            to.insert(to.end(), room_ + at_, room_ + at_ + part);
            at_ += part, size -= part;
            if (whole) percent = static_cast<int>(to.size() * 100 / whole);
        }
        return true;
    }
    Stream& from_;
    uint8_t room_[8192];
    size_t at_ = 0, have_ = 0;
    bool isOver_ = false;
};

Maybe find(const std::string& host, const Trust& trust, in_addr& address, const Progress& progress) {
    if (trust.testPort) return address.s_addr = htonl(INADDR_LOOPBACK), std::nullopt;
    addrinfo how = {}, *found = nullptr;
    how.ai_family = AF_INET, how.ai_socktype = SOCK_STREAM;
    const int e = getaddrinfo(host.c_str(), nullptr, &how, &found);
    if (e == 0 && found) std::memcpy(&address, &reinterpret_cast<const sockaddr_in*>(found->ai_addr)->sin_addr, sizeof address);
    else if (!askServers(host, configuredServers(), address, progress.stop)) return Failure{Trouble::NoNetwork, host + ": not found, " + number(e)};
    if (found) freeaddrinfo(found);
    // A console whose updates are blocked often gets such an answer for a name that is on a list.
    if (const uint32_t a = ntohl(address.s_addr); a == 0 || a >> 24 == 127) return Failure{Trouble::NoNetwork, host + ": blocked by the DNS"};
    return std::nullopt;
}

Maybe once(const Address& a, const Wanted& wanted, const Trust& trust, uint64_t until, Progress& progress, std::vector<uint8_t>& body, std::string& movedTo) {
    in_addr address = {};
    if (auto f = find(a.host, trust, address, progress)) return f;
    Line line(until, progress.stop);
    if (!line.open(address, trust.testPort ? trust.testPort : 443)) return Failure{Trouble::NoNetwork, a.host + ": no connection, error " + std::to_string(errno)};
    const auto safe = std::make_unique<Safe>();
    if (auto f = safe->open(line, a.host, trust)) return f;
    if (!safe->write("GET " + a.path + " HTTP/1.1\r\nHost: " + a.host + "\r\nUser-Agent: Chancla\r\nAccept: */*\r\nConnection: close\r\n\r\n")) return Failure{Trouble::Cut, a.host + ": broke off while asking"};
    const auto reply = std::make_unique<Reply>(*safe);
    if (auto f = reply->head()) return f->detail = a.host + ": " + f->detail, f;
    if (reply->status / 100 == 3 && !reply->movedTo.empty() && wanted.mayMove) return movedTo = reply->movedTo, std::nullopt;
    if (reply->status != 200) return Failure{Trouble::Refused, a.host + ": answer " + std::to_string(reply->status)};
    if (auto f = reply->body(body, wanted.most, progress.percent)) return f->detail = a.host + ": " + f->detail, f;
    return std::nullopt;
}

}

Fetched fetch(const Wanted& wanted, const Trust& trust, Progress& progress) {
    constexpr int mostMoves = 5;
    const uint64_t until = clockMs() + static_cast<uint64_t>(wanted.patience);
    std::string url = wanted.url;
    Fetched result;
    for (int move = 0; move <= mostMoves; move++) {
        const auto address = split(url);
        if (!address) return {Trouble::Refused, "not an address that can be used", {}};
        std::string movedTo;
        if (const auto f = once(*address, wanted, trust, until, progress, result.body, movedTo)) return {f->trouble, f->detail, {}};
        if (movedTo.empty()) return result.detail = address->host + ": " + std::to_string(result.body.size()) + " bytes", result;
        url = movedTo[0] == '/' ? "https://" + address->host + movedTo : movedTo;
    }
    return {Trouble::Refused, "sent from one place to the next", {}};
}

Said askHere(uint16_t port, const char* method, const std::string& path, const std::vector<uint8_t>* body, int patience, Progress& progress) {
    constexpr size_t most = 1 << 20;
    Line line(clockMs() + static_cast<uint64_t>(patience), progress.stop);
    if (!line.open({htonl(INADDR_LOOPBACK)}, port)) return {0, "", "no connection, error " + std::to_string(errno)};
    const std::string head = std::string(method) + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\nUser-Agent: Chancla\r\nX-PLDMGR-Request: 1\r\nContent-Length: " + std::to_string(body ? body->size() : 0) + "\r\nConnection: close\r\n\r\n";
    const auto give = [&](const void* from, size_t size) {
        for (size_t at = 0; at < size;) {
            const ssize_t sent = line.give(static_cast<const uint8_t*>(from) + at, size - at);
            if (sent <= 0) return false;
            at += static_cast<size_t>(sent);
        }
        return true;
    };
    // Who refuses may do so before all of it was sent, so there can be an answer although the sending broke.
    const bool isSent = give(head.data(), head.size()) && (!body || give(body->data(), body->size()));
    Plain plain(line);
    const auto reply = std::make_unique<Reply>(plain);
    if (const auto f = reply->head()) return {0, "", (isSent ? "" : "not all of it was taken, ") + f->detail};
    std::vector<uint8_t> text;
    std::atomic<int> part;
    if (const auto f = reply->body(text, most, part)) return {0, "", f->detail};
    return {reply->status, {text.begin(), text.end()}, ""};
}

Fetched giveToLoader(const std::vector<uint8_t>& file, uint16_t port, Progress& progress) {
    constexpr uint64_t patience = 20000;
    constexpr int toRefuse = 2000; // how long it has for saying that it does not want it. When it starts it, it says nothing
    Line line(clockMs() + patience, progress.stop);
    if (!line.open({htonl(INADDR_LOOPBACK)}, port)) return {Trouble::NoLoader, "port " + std::to_string(port) + " does not answer, error " + std::to_string(errno), {}};
    for (size_t at = 0; at < file.size();) {
        const ssize_t sent = line.give(&file[at], file.size() - at);
        if (sent <= 0) return {Trouble::NoLoader, "it stopped taking the file after " + std::to_string(at) + " bytes", {}};
        at += static_cast<size_t>(sent);
    }
    char text[120] = {};
    const ssize_t said = line.take(text, sizeof text - 1, toRefuse);
    std::string words(text, said > 0 ? strnlen(text, static_cast<size_t>(said)) : 0);
    while (!words.empty() && static_cast<unsigned char>(words.back()) < ' ') words.pop_back();
    if (words.find("rror") != std::string::npos || words.find("nknown") != std::string::npos) return {Trouble::NotStarted, "it says: " + words, {}};
    return {Trouble::None, words.empty() ? "it took the file" : "it took the file and says: " + words, {}};
}

}

// Random numbers for Mbed TLS, from the system.
extern "C" psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t*, uint8_t* to, size_t size, size_t* length) {
    static const int source = open("/dev/urandom", O_RDONLY);
    for (*length = 0; *length < size;) {
        const ssize_t got = source < 0 ? -1 : read(source, to + *length, size - *length);
        if (got <= 0) return PSA_ERROR_INSUFFICIENT_ENTROPY;
        *length += static_cast<size_t>(got);
    }
    return PSA_SUCCESS;
}
