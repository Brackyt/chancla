// Where Chancla-dump.elf sends to. tools/receive.py writes it into its copy of the file, just before it sends that to the
// console. Without it nothing is sent anywhere.
#pragma once
#include <netinet/in.h>
#include <stdint.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>

namespace chancla {

struct Target {
    static constexpr char goodMark[17] = "CHANCLA-DUMP-TO:";
    char mark[16];
    uint8_t address[4]; // all 0: nobody
    uint8_t port[2];    // the higher byte first
    uint8_t token[16];
};

inline int connectTo(const Target& target) {
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    std::memcpy(&to.sin_addr, target.address, 4), std::memcpy(&to.sin_port, target.port, 2);
    const int line = to.sin_addr.s_addr ? socket(AF_INET, SOCK_STREAM, 0) : -1;
    if (line >= 0 && connect(line, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0) return close(line), -1;
    return line;
}

inline bool sendAll(int line, const void* bytes, size_t size) {
    const auto* p = static_cast<const char*>(bytes);
    while (size) {
        const ssize_t sent = send(line, p, size, 0);
        if (sent <= 0) return false;
        p += sent, size -= static_cast<size_t>(sent);
    }
    return true;
}

}
