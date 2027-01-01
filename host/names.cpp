#include "names.h"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __PROSPERO__
#include <dlfcn.h>
#endif

#include <cstdlib>
#include <cstring>

namespace chancla {

namespace {

// The place behind a name in an answer. 0: it makes no sense.
size_t behindName(const uint8_t* text, size_t size, size_t at) {
    while (at < size) {
        const uint8_t length = text[at];
        if (length >= 0xc0) return at + 2 <= size ? at + 2 : 0; // goes on somewhere else
        if (length >= 0x40) return 0;
        at += 1u + length;
        if (length == 0) return at;
    }
    return 0;
}

bool readAnswer(const uint8_t* text, size_t size, uint16_t id, in_addr& address) {
    const auto number = [&](size_t at) { return static_cast<unsigned>(text[at] << 8 | text[at + 1]); };
    constexpr size_t head = 12;
    if (size < head || number(0) != id || !(text[2] & 0x80) || (text[3] & 15) != 0) return false;
    size_t at = head;
    for (unsigned i = number(4); i > 0; i--)
        if (!(at = behindName(text, size, at)) || (at += 4) > size) return false;
    for (unsigned i = number(6); i > 0; i--) {
        if (!(at = behindName(text, size, at)) || at + 10 > size) return false;
        const unsigned kind = number(at), family = number(at + 2), length = number(at + 8);
        at += 10;
        if (at + length > size) return false;
        if (kind == 1 && family == 1 && length == 4) return std::memcpy(&address, text + at, 4), true;
        at += length; // another name for it comes first
    }
    return false;
}

}

bool askServers(const std::string& name, const std::vector<in_addr>& servers, in_addr& address, const std::atomic<bool>& stop, uint16_t port) {
    constexpr int patience = 2500, glance = 100;
    for (const in_addr server : servers) {
        const auto id = static_cast<uint16_t>(arc4random());
        std::vector<uint8_t> question = {static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id), 1, 0, 0, 1, 0, 0, 0, 0, 0, 0}; // one question, and please ask on
        for (size_t from = 0; from <= name.size();) {
            const size_t dot = std::min(name.find('.', from), name.size()), length = dot - from;
            if (length == 0 || length > 63) return false;
            question.push_back(static_cast<uint8_t>(length));
            question.insert(question.end(), name.begin() + static_cast<ptrdiff_t>(from), name.begin() + static_cast<ptrdiff_t>(dot));
            from = dot + 1;
        }
        question.insert(question.end(), {0, 0, 1, 0, 1}); // the end, an IPv4 address, of the internet
        sockaddr_in to = {};
        to.sin_family = AF_INET, to.sin_addr = server, to.sin_port = htons(port);
        const int line = socket(AF_INET, SOCK_DGRAM, 0);
        if (line < 0) return false;
        bool isFound = false;
        if (connect(line, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0 && send(line, question.data(), question.size(), 0) == static_cast<ssize_t>(question.size())) {
            for (int waited = 0; waited < patience && !isFound && !stop; waited += glance) {
                pollfd one = {.fd = line, .events = POLLIN, .revents = 0};
                if (poll(&one, 1, glance) <= 0) continue;
                uint8_t text[1500];
                const ssize_t got = recv(line, text, sizeof text, 0);
                if (got < 0) break; // nobody is there
                isFound = readAnswer(text, static_cast<size_t>(got), id, address);
            }
        }
        close(line);
        if (isFound) return true;
    }
    return false;
}

std::vector<in_addr> configuredServers() {
    std::vector<in_addr> servers;
#ifdef __PROSPERO__
    // Opened only now: nothing else needs it, and Chancla has to start without it too.
    constexpr int first = 17, second = 18;
    void* const library = dlopen("libSceNetCtl.sprx", RTLD_LAZY);
    const auto info = library ? reinterpret_cast<int (*)(int, void*)>(dlsym(library, "sceNetCtlGetInfo")) : nullptr;
    for (const int which : {first, second}) {
        char text[256] = {};
        in_addr server = {};
        if (info && info(which, text) == 0 && (text[sizeof text - 1] = 0, inet_aton(text, &server)) && server.s_addr) servers.push_back(server);
    }
#endif
    return servers;
}

}
