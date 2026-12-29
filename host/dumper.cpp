#include "dumper.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace chancla {

void Sha256::block(const uint8_t* p) {
    static constexpr uint32_t k[] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = uint32_t{p[4 * i]} << 24 | uint32_t{p[4 * i + 1]} << 16 | uint32_t{p[4 * i + 2]} << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        const uint32_t a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + w[i - 7] + (std::rotr(a, 7) ^ std::rotr(a, 18) ^ a >> 3) + (std::rotr(b, 17) ^ std::rotr(b, 19) ^ b >> 10);
    }
    uint32_t s[8];
    std::memcpy(s, state_, sizeof s);
    for (int i = 0; i < 64; i++) {
        const uint32_t one = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
        const uint32_t two = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        std::memmove(s + 1, s, 7 * sizeof *s);
        s[4] += one, s[0] = one + two;
    }
    for (int i = 0; i < 8; i++) state_[i] += s[i];
}

void Sha256::add(const void* bytes, size_t size) {
    const auto* p = static_cast<const uint8_t*>(bytes);
    while (size) {
        const size_t have = length_ % 64, part = std::min(size, 64 - have);
        if (have == 0 && part == 64) block(p);
        else if (std::memcpy(rest_ + have, p, part); have + part == 64) block(rest_);
        length_ += part, p += part, size -= part;
    }
}

void Sha256::end(uint8_t (&out)[32]) {
    const uint64_t bits = length_ * 8;
    constexpr uint8_t one = 0x80, zero = 0;
    add(&one, 1);
    while (length_ % 64 != 56) add(&zero, 1);
    uint8_t size[8];
    for (int i = 0; i < 8; i++) size[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
    add(size, 8);
    for (int i = 0; i < 32; i++) out[i] = static_cast<uint8_t>(state_[i / 4] >> (24 - 8 * (i % 4)));
}

std::string Dumper::run(const uint8_t (&token)[16], const Send& send) {
    constexpr uint64_t imageMost = 0x10000000, page = 0x1000, part = 0x100000;
    const auto game = console_.findGame();
    if (!game) return "GTA VI is not running";
    DumpHead head = {};
    std::memcpy(head.magic, DumpHead::goodMagic, sizeof head.magic), std::memcpy(head.token, token, sizeof head.token);
    snprintf(head.title, sizeof head.title, "%s", game->title.c_str());
    head.base = console_.base(game->pid), head.version = 1;
    if (!head.base) return "the game is still starting";

    std::vector<DumpRange> ranges;
    for (const Range& r : console_.map(game->pid))
        if (r.start >= head.base && r.end <= head.base + imageMost && r.end > r.start && r.protection) ranges.push_back({r.start, r.end, static_cast<uint32_t>(r.protection), 0});
    std::ranges::sort(ranges, {}, &DumpRange::start);
    if (ranges.empty()) return "the game is still starting";
    std::vector<uint8_t> bytes(part);
    // A copy that hides its code reads as nothing or as zeros.
    if (!console_.read(game->pid, head.base, bytes.data(), page) || std::ranges::all_of(bytes.begin(), bytes.begin() + page, [](uint8_t b) { return b == 0; }))
        return "this copy of the game hides its code";

    head.ranges = static_cast<uint32_t>(ranges.size());
    Sha256 sum;
    const auto give = [&](const void* from, size_t size) { return sum.add(from, size), send(from, size); };
    if (!give(&head, sizeof head) || !give(ranges.data(), ranges.size() * sizeof ranges[0])) return "the connection broke";
    DumpTail tail = {};
    for (const DumpRange& r : ranges)
        for (uint64_t at = r.start; at < r.end; at += part) {
            const size_t size = std::min(part, r.end - at);
            if (!console_.read(game->pid, at, bytes.data(), size))
                for (size_t i = 0; i < size; i += page) {
                    const size_t piece = std::min<size_t>(page, size - i);
                    if (!console_.read(game->pid, at + i, &bytes[i], piece)) std::memset(&bytes[i], 0, piece), tail.unread += piece;
                }
            if (!give(bytes.data(), size)) return "the connection broke";
            if (!console_.isAlive(game->pid)) return "the game closed";
        }
    sum.add(&tail.unread, sizeof tail.unread);
    sum.end(tail.sum);
    return send(&tail, sizeof tail) ? "" : "the connection broke";
}

}
