#include "dumper.h"

#include <algorithm>
#include <cstring>

namespace chancla {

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
