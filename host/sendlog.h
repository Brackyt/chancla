// The two log files over a line: a mark, the token, and for each its size (4 bytes, 0 when it is not there) and its bytes.
#pragma once
#include <fcntl.h>

#include <string>
#include <vector>

#include "target.h"

namespace chancla {

inline bool sendLogs(int line, const uint8_t (&token)[16], const std::string& folder) {
    constexpr size_t most = 8 << 20;
    if (!sendAll(line, "CHANCLOG", 8) || !sendAll(line, token, sizeof token)) return false;
    for (const char* name : {"chancla.log", "chancla.old.log"}) {
        std::vector<char> text;
        const int file = open((folder + name).c_str(), O_RDONLY);
        char piece[1 << 14];
        for (ssize_t got; file >= 0 && text.size() < most && (got = read(file, piece, sizeof piece)) > 0;) text.insert(text.end(), piece, piece + got);
        if (file >= 0) close(file);
        const auto size = static_cast<uint32_t>(text.size());
        if (!sendAll(line, &size, 4) || !sendAll(line, text.data(), size)) return false;
    }
    return true;
}

}
