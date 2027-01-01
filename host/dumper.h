// Reads the running game's own image out of memory and hands it on piece by piece. Writes nothing to the game.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "console.h"
#include "sha256.h"

namespace chancla {

// tools/receive.py reads the same: the head, the ranges, everything that is in them one after another, the tail.
struct DumpHead {
    static constexpr char goodMagic[9] = "CHANDUMP";
    char magic[8];
    uint8_t token[16]; // of the one who asked
    char title[16];
    uint64_t base;
    uint32_t version, ranges;
};
struct DumpRange {
    uint64_t start, end;
    uint32_t protection, zero;
};
struct DumpTail {
    uint64_t unread; // bytes that could not be read and are zeros here
    uint8_t sum[32]; // SHA-256 over everything before it
};

class Dumper {
public:
    using Send = std::function<bool(const void*, size_t)>;
    explicit Dumper(Console& console) : console_(console) {}
    // An empty text when all of it was sent, else why not.
    std::string run(const uint8_t (&token)[16], const Send& send);

private:
    Console& console_;
};

}
