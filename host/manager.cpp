#include "manager.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <cctype>

namespace chancla {

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isAnyOf(char c, const char* these) { return std::string_view(these).find(c) != std::string_view::npos; }
std::string lowered(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The manager names a place after the file: without its ending, a version and the kind of console.
std::string baseOf(const std::string& file) {
    std::string s = file.substr(0, file.rfind('.'));
    for (size_t i = 0; i + 1 < s.size(); i++) {
        const size_t next = i + 1 + ((s[i + 1] == 'v' || s[i + 1] == 'V') ? 1 : 0);
        if (isAnyOf(s[i], "_-. ") && next < s.size() && isDigit(s[next])) s.resize(i);
    }
    const std::string end = s.size() >= 4 ? lowered(s.substr(s.size() - 4)) : "";
    if (!end.empty() && isAnyOf(end[0], "_-. ") && (end.substr(1) == "ps4" || end.substr(1) == "ps5")) s.resize(s.size() - 4);
    return s;
}
// It keeps its name. Only a version in it becomes the new one.
std::string newName(const std::string& file, const std::string& version) {
    const size_t start = baseOf(file).size(), dot = file.rfind('.');
    size_t from = start + 1;
    if (from < dot && (file[from] == 'v' || file[from] == 'V')) from++;
    if (from >= dot || !isDigit(file[from])) return file;
    size_t end = from;
    while (end < dot && (isDigit(file[end]) || (file[end] == '.' && isDigit(file[end + 1])))) end++;
    return file.substr(0, from) + version + file.substr(end);
}
std::string placeOf(const std::string& base) {
    std::string s;
    bool isGap = true;
    for (const char c : base) {
        if (std::isalnum(static_cast<unsigned char>(c))) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c))), isGap = false;
        else if ((c == '.' || c == '_') && !s.empty() && s.back() != '.') s += c, isGap = false;
        else if (!isGap) s += '-', isGap = true;
    }
    while (!s.empty() && isAnyOf(s.back(), "-._")) s.pop_back();
    return s;
}

std::string encoded(const std::string& s) {
    std::string to;
    for (const char c : s) {
        if (std::isalnum(static_cast<unsigned char>(c)) || isAnyOf(c, "-._~")) { to += c; continue; }
        char three[4];
        snprintf(three, sizeof three, "%%%02X", static_cast<unsigned char>(c));
        to += three;
    }
    return to;
}

// One text out of its answers, which are flat enough for that. Empty: not there.
std::string textIn(const std::string& answer, const std::string& name) {
    const std::string start = "\"" + name + "\":\"";
    const size_t at = answer.find(start);
    if (at == std::string::npos) return "";
    const size_t from = at + start.size(), end = answer.find('"', from);
    return end == std::string::npos ? "" : answer.substr(from, std::min<size_t>(end - from, 200));
}
bool has(const std::string& answer, const char* what) { return answer.find(what) != std::string::npos; }

}

std::optional<Entry> entryOf(const std::string& path) {
    constexpr std::string_view root = "/data/pldmgr/payloads/";
    if (path.compare(0, root.size(), root) != 0) return std::nullopt;
    const std::string rest = path.substr(root.size());
    const size_t one = rest.find('/'), two = one == std::string::npos ? one : rest.find('/', one + 1);
    if (two == std::string::npos || rest.find('/', two + 1) != std::string::npos || has(rest, "..")) return std::nullopt;
    const std::string kind = rest.substr(0, one), place = rest.substr(one + 1, two - one - 1), file = rest.substr(two + 1);
    const std::string name = lowered(file);
    // Our small tools have the name too, and stay what they are.
    if (!has(name, "chancla") || has(name, "leave") || has(name, "-log") || has(name, "-dump") || file.rfind('.') == std::string::npos) return std::nullopt;
    if (kind == "repo") return place.compare(0, 8, "chancla@") == 0 ? std::optional(Entry{kind + "/" + place, ""}) : std::nullopt;
    const std::string base = baseOf(file);
    // A second copy of the same name has a place that no file name leads to. Another one would be replaced instead.
    return kind == "local" && !base.empty() && placeOf(base) == place ? std::optional(Entry{kind + "/" + place, base}) : std::nullopt;
}

bool isFromDevice(int line) {
    sockaddr_in who = {}, own = {};
    socklen_t size = sizeof who, ownSize = sizeof own;
    if (getpeername(line, reinterpret_cast<sockaddr*>(&who), &size) != 0 || who.sin_family != AF_INET || !who.sin_addr.s_addr) return false;
    // This console can also have used its own address in the network.
    return ntohl(who.sin_addr.s_addr) >> 24 != 127 && (getsockname(line, reinterpret_cast<sockaddr*>(&own), &ownSize) != 0 || own.sin_addr.s_addr != who.sin_addr.s_addr);
}

// The next text in quotes from there on, and moves behind it.
static std::string nextText(const std::string& s, size_t& at) {
    const size_t from = s.find('"', at), end = from == std::string::npos ? from : s.find('"', from + 1);
    if (end == std::string::npos) return at = end, "";
    at = end + 1;
    return s.substr(from + 1, end - from - 1);
}

std::string startedByManager(uint16_t port, Progress& progress) {
    const Said said = askHere(port, "GET", "/history_list", nullptr, 1000, progress);
    size_t at = said.status == 200 ? said.body.find('[') : std::string::npos;
    const std::string path = at == std::string::npos ? "" : nextText(said.body, at);
    const bool isOnDrive = path.compare(0, 8, "/mnt/usb") == 0 && !has(path, "/ps5_autoloader"); // that one it asks to leave alone
    return entryOf(path) || isOnDrive ? path : "";
}

std::string onlyOneOfManager(uint16_t port, Progress& progress) {
    const Said said = askHere(port, "GET", "/list_payloads", nullptr, 3000, progress);
    std::string only;
    constexpr std::string_view name = "\"path\":";
    for (size_t at = said.status == 200 ? 0 : std::string::npos; (at = said.body.find(name, at)) != std::string::npos;) {
        at += name.size();
        const std::string path = nextText(said.body, at);
        if (!entryOf(path)) continue;
        if (!only.empty()) return "";
        only = path;
    }
    return only;
}

Fetched storeInManager(const std::string& path, const std::string& version, const std::vector<uint8_t>& file, uint16_t port, Progress& progress) {
    constexpr int shortly = 5000, toUpload = 30000, toDownload = 90000;
    const auto no = [](const std::string& why) { return Fetched{Trouble::NotStored, why, {}}; };
    const auto entry = entryOf(path);
    if (!entry) return no("not a file that can be replaced");
    const Said info = askHere(port, "GET", "/api/v1/info", nullptr, shortly, progress);
    if (info.status == 0) return no("it does not answer, " + info.detail);
    if (info.status != 200) return no("it is too old for this, at least 0.6.5 is needed");
    if (!has(info.body, "\"enabled\":true")) return no("its Payload API is switched off");
    if (entry->base.empty()) {
        // From a list: it gets the new version from there itself. First it has to look at the list again.
        askHere(port, "GET", "/api/v1/status?id=chancla&refresh=1", nullptr, toDownload, progress);
        const Said said = askHere(port, "POST", "/api/v1/update?slot=" + encoded(entry->slot), nullptr, toDownload, progress);
        const std::string now = textIn(said.body, "version");
        if (said.status == 200 && has(said.body, "\"ok\":true") && (now == version || now == "v" + version)) return {Trouble::None, entry->slot + " is " + now + " now", {}};
        return no(said.status == 200 ? "it has " + now : "answer " + std::to_string(said.status) + " " + textIn(said.body, "error") + said.detail);
    }
    // Uploaded by hand: the same as uploading it once more and choosing to replace.
    const std::string name = newName(path.substr(path.rfind('/') + 1), version);
    const Said said = askHere(port, "POST", "/manage:upload?filename=" + encoded(name) + "&mode=replace", &file, toUpload, progress);
    if (said.status != 200) return no("answer " + std::to_string(said.status) + " " + said.detail);
    return {Trouble::None, entry->slot + " is " + name + " now", {}};
}

}
