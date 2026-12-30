#include "inspect.h"

#include <algorithm>
#include <cstring>
#include <set>

#include "fact_tables.h"
#include "link.h"

namespace chancla {

namespace {

constexpr uint64_t libraries = 0x80000000, userEnd = 1ull << 47;
constexpr int run = 4;

template <class Look> void eachFact(Kind kind, const Game& game, Look look) {
    for (uint32_t i = 0; i < factCount; i++)
        if (game.version->rows[i].kind == kind && game.version->rows[i].address) look(static_cast<Fact>(i), game.version->rows[i]);
}

}

const char* nameOf(Fact fact) { return factNames[static_cast<uint32_t>(fact)]; }

// A game that is closing reads as zeros, which looks like all kinds of things. So the last question is always that.
Verdict Inspector::inspect(Game& game, std::string& why) {
    const Verdict verdict = lookAt(game, why);
    if (console_.isAlive(game.pid)) return verdict;
    why = "the game closed";
    return Verdict::Closed;
}

Verdict Inspector::lookAt(Game& game, std::string& why) {
    game.base = console_.base(game.pid);
    if (!game.base) return why = "the game has no place in memory yet", Verdict::Starting;

    // Other tools may have cut the code into several ranges.
    uint64_t codeEnd = game.base;
    data_.clear();
    std::vector<Range> all = console_.map(game.pid);
    std::ranges::sort(all, {}, &Range::start);
    for (const Range& r : all) {
        if (r.start == codeEnd && (r.protection & run)) codeEnd = r.end;
        else if (r.start >= codeEnd && r.start < game.base + 0x10000000 && !(r.protection & run) && (r.protection & 1)) data_.push_back(r);
    }
    if (codeEnd == game.base || data_.empty()) return why = "its memory map is not complete yet", Verdict::Starting;

    game.version = nullptr;
    for (const Version& v : versions)
        if (v.codeSize == codeEnd - game.base) game.version = &v;
    if (!game.version) return why = "its code has a size of " + hex(codeEnd - game.base) + ", which no version we know has", Verdict::Unknown;

    uint8_t first[0x100];
    const bool isRead = console_.readSurely(game.pid, game.base, first, sizeof first);
    game.isHidden = !isRead || std::ranges::count(first, 0) == sizeof first;
    if (game.isHidden) console_.codeIsHidden(game.pid); // before anything else: only what never touches code from now on
    game.missing.reset();
    game.found.clear();
    game.oldLink = 0;
    const Verdict call = game.isHidden ? game.isCallFree = false, Verdict::Good : checkCall(game, why);
    if (call != Verdict::Good) return call;
    const Verdict slots = checkSlots(game, why);
    if (slots != Verdict::Good) return slots;
    // Without its code the natives cannot be asked for their ids. That a function starts at each of their places, and that the
    // code has the size of this version and the slots their routines, has to do.
    if ((!game.isHidden && !checkNatives(game, why)) || !checkRoutines(game, why) || !checkData(game, why)) return Verdict::Wrong;
    if (game.isHidden) console_.log("its code is hidden: only its data is used");
    why = game.missing.none() ? "everything is in its place" : "all that is needed is in its place, " + std::to_string(game.missing.count()) + " options are not";
    return Verdict::Good;
}

uint64_t Inspector::linkBefore(int pid, uint64_t entry) {
    if (entry < 0x10000 || entry % 16 != 0) return 0;
    const auto mark = console_.value<Marker>(pid, entry - sizeof(Marker));
    if (!mark || mark->magic != Marker::goodMagic) return 0;
    const uint64_t link = entry + static_cast<uint64_t>(mark->toLink);
    return console_.value<uint64_t>(pid, link) == Link::goodMagic ? link : 0;
}

// The call inside a native that is made several times in each frame. All bytes around it have to be the game's own.
Verdict Inspector::checkCall(Game& game, std::string& why) {
    constexpr uint8_t before[] = {0x48, 0x8d, 0x3d}, after[] = {0x48, 0x8b, 0x3d}; // the lock into rdi, the player into rdi
    const FactRow& row = game.row(Fact::FrameCall);
    const uint64_t at = game.at(Fact::FrameCall);
    uint8_t code[19];
    if (!console_.readSurely(game.pid, at - 7, code, sizeof code)) return why = "the frame call cannot be read", Verdict::Starting;
    const auto number = [&](size_t i) { int32_t n; std::memcpy(&n, code + i, 4); return static_cast<uint64_t>(int64_t{n}); };
    const uint64_t target = at + 5 + number(8);
    const bool isLock = std::memcmp(code, before, 3) == 0 && at + number(3) == game.at(Fact::GameLock);
    const bool isPlayer = std::memcmp(code + 12, after, 3) == 0 && at + 12 + number(15) == game.at(Fact::PlayerPointer);
    game.isCallFree = isLock && isPlayer && code[7] == 0xe8 && target == game.version->live(row.extra, game.base);
    if (game.isCallFree) return Verdict::Good;
    if (code[7] == 0xe8 && (game.oldLink = linkBefore(game.pid, target))) return why = "an older build of this menu is in there", Verdict::Ours;
    // Some repacked copies have a jump of their own here. Then our frames come from the script slot.
    console_.log("frame call: changed by somebody, not used");
    return Verdict::Good;
}

Verdict Inspector::checkSlots(Game& game, std::string& why) {
    Verdict result = Verdict::Good;
    const auto inImage = [&](uint64_t v) { return v >= game.base && v < game.base + game.version->codeSize; };
    eachFact(Kind::Slot, game, [&](Fact fact, const FactRow& row) {
        const auto value = console_.value<uint64_t>(game.pid, game.at(fact));
        if (result != Verdict::Good || value == game.version->live(row.extra, game.base)) return;
        const uint64_t v = value.value_or(0);
        if (const uint64_t old = linkBefore(game.pid, v)) return void((game.oldLink = old, why = "an older build of this menu is in there", result = Verdict::Ours));
        why = std::string(nameOf(fact)) + " holds " + hex(v);
        // Before the game has moved its own addresses to where it is, they are those of the file.
        result = !inImage(v) && v < game.version->image + game.version->codeSize ? Verdict::Starting : inImage(v) ? Verdict::Wrong : Verdict::Occupied;
    });
    eachFact(Kind::Import, game, [&](Fact fact, const FactRow& row) {
        if (result != Verdict::Good) return;
        const uint64_t jump = game.version->live(row.extra, game.base), slot = game.at(fact);
        uint8_t code[6];
        int32_t distance = 0;
        const bool isRead = !game.isHidden && console_.readSurely(game.pid, jump, code, sizeof code);
        if (isRead) std::memcpy(&distance, code + 2, 4);
        if (game.isHidden) {}
        else if (!isRead || code[0] != 0xff || code[1] != 0x25 || jump + 6 + static_cast<uint64_t>(int64_t{distance}) != slot) {
            why = std::string("no jump uses ") + nameOf(fact);
            result = Verdict::Wrong;
            return;
        }
        const uint64_t v = console_.value<uint64_t>(game.pid, slot).value_or(0);
        if (const uint64_t old = linkBefore(game.pid, v)) return void((game.oldLink = old, why = "an older build of this menu is in there", result = Verdict::Ours));
        if (v >= libraries && v < userEnd) return;
        why = std::string(nameOf(fact)) + " holds " + hex(v);
        // Until its first use it leads back behind the jump, at first without the place of the game added.
        result = v == 0 || v == jump + 6 || v == jump + 6 - game.base ? Verdict::Starting : Verdict::Occupied;
    });
    return result;
}

bool Inspector::checkNatives(Game& game, std::string& why) {
    constexpr size_t part = 0x400, longest = 0x3000;
    int good = 0, all = 0;
    bool isWhole = true;
    std::vector<Fact> lost;
    eachFact(Kind::Native, game, [&](Fact fact, const FactRow& row) {
        std::vector<uint8_t> code;
        uint8_t id[8];
        std::memcpy(id, &row.extra, sizeof id);
        bool isThere = false;
        while (!isThere && code.size() < longest) {
            code.resize(code.size() + part);
            if (!console_.read(game.pid, game.at(fact) + code.size() - part, &code[code.size() - part], part)) break;
            isThere = std::ranges::search(code, id).begin() != code.end();
        }
        all++, good += isThere;
        if (isThere) return;
        lost.push_back(fact);
    });
    if (!lost.empty()) searchNatives(game, lost);
    for (const Fact fact : lost) {
        if (game.found.contains(fact)) { good++; continue; }
        const FactRow& row = game.row(fact);
        console_.log(std::string("native ") + nameOf(fact) + " is not at " + hex(row.address) + (row.isCore ? "" : ", its options are off"));
        if (!row.isCore) { game.missing.set(static_cast<uint32_t>(fact)); continue; }
        isWhole = false;
        why += std::string(why.empty() ? "" : ", ") + nameOf(fact) + " is not at " + hex(row.address);
    }
    console_.log("natives: " + std::to_string(good) + " of " + std::to_string(all) + " carry their id");
    return isWhole;
}

// Each native carries its own 64-bit id in its code, in every version. Goes once through all of the code. Only an id that is
// in one single function counts: its start is the native. The natives that are at their place are looked for in the same way.
// Should this way get only one of those wrong, it is not trusted for the others either.
void Inspector::searchNatives(Game& game, const std::vector<Fact>& lost) {
    constexpr size_t part = 0x100000, overlap = 7;
    constexpr uint64_t longest = 0x3000;
    if (starts_.empty() || startsOf_ != game.pid) starts_ = functionStarts(game), startsOf_ = game.pid;
    if (starts_.empty()) return;
    console_.log("natives: looking for " + std::to_string(lost.size()) + " in all of the code");
    std::map<uint64_t, std::set<uint32_t>> places;
    eachFact(Kind::Native, game, [&](Fact, const FactRow& row) { places[row.extra]; });
    std::vector<char> isFirst(0x10000); // by the first two bytes, as nearly every place is none of them
    for (const auto& [id, _] : places) isFirst[id & 0xffff] = true;
    std::vector<uint8_t> code(part + overlap);
    for (uint64_t at = 0; at < game.version->codeSize; at += part) {
        const size_t size = std::min<uint64_t>(part + overlap, game.version->codeSize - at);
        if (!console_.read(game.pid, game.base + at, code.data(), size)) continue;
        for (size_t i = 0; i + 8 <= size; i++) {
            if (!isFirst[code[i] | code[i + 1] << 8]) continue;
            uint64_t id;
            std::memcpy(&id, &code[i], 8);
            const auto place = places.find(id);
            const auto next = std::ranges::upper_bound(starts_, static_cast<uint32_t>(at + i));
            if (place != places.end() && next != starts_.begin() && at + i - *(next - 1) < longest) place->second.insert(*(next - 1));
        }
    }
    int right = 0, wrong = 0;
    eachFact(Kind::Native, game, [&](Fact fact, const FactRow& row) {
        if (std::ranges::find(lost, fact) != lost.end()) return;
        const auto& in = places[row.extra];
        in.size() == 1 && *in.begin() == row.address - game.version->image ? right++ : wrong++;
    });
    console_.log("natives: this way finds " + std::to_string(right) + " of the known ones, and not " + std::to_string(wrong));
    if (wrong > 0 || right < 20) return;
    for (const Fact fact : lost) {
        const auto& in = places[game.row(fact).extra];
        if (in.size() == 1) game.found[fact] = game.base + *in.begin();
        console_.log(std::string("native ") + nameOf(fact) + (in.size() == 1 ? ": found at " + hex(game.version->image + *in.begin()) : in.empty() ? ": nowhere" : ": in several functions, not used"));
    }
}

std::vector<uint32_t> Inspector::functionStarts(const Game& game) {
    constexpr size_t part = 0x10000;
    constexpr uint8_t mark[] = {0x01, 0x1b, 0x03, 0x3b}; // version 1, and how its numbers are written
    constexpr uint32_t fewest = 1000, most = 4'000'000;
    std::vector<uint8_t> bytes(part);
    for (const Range& r : data_) {
        for (uint64_t at = r.start; at < r.end; at += part) {
            const size_t size = std::min<uint64_t>(part, r.end - at);
            if (!console_.read(game.pid, at, bytes.data(), size)) continue;
            for (size_t i = 0; i + 12 <= size; i += 4) {
                if (std::memcmp(&bytes[i], mark, sizeof mark) != 0) continue;
                uint32_t count;
                std::memcpy(&count, &bytes[i + 8], 4);
                const uint64_t table = at + i;
                if (count < fewest || count > most || table + 12 + uint64_t{count} * 8 > r.end) continue;
                std::vector<int32_t> rows(size_t{count} * 2);
                if (!console_.read(game.pid, table + 12, rows.data(), rows.size() * 4)) continue;
                std::vector<uint32_t> starts;
                starts.reserve(count);
                for (size_t n = 0; n < rows.size(); n += 2) {
                    const uint64_t start = table + static_cast<uint64_t>(int64_t{rows[n]}) - game.base;
                    if (start >= game.version->codeSize || (!starts.empty() && start < starts.back())) break;
                    starts.push_back(static_cast<uint32_t>(start));
                }
                if (starts.size() == count) return starts;
            }
        }
    }
    return {};
}

bool Inspector::checkRoutines(Game& game, std::string& why) {
    if (starts_.empty() || startsOf_ != game.pid) starts_ = functionStarts(game), startsOf_ = game.pid;
    console_.log("functions: " + std::to_string(starts_.size()) + " in the game's own table");
    if (starts_.empty()) return why = "the game's table of functions was not found", false;
    const auto check = [&](Fact fact, uint64_t address) {
        if (game.missing[static_cast<uint32_t>(fact)]) return;
        const auto start = static_cast<uint32_t>(address - game.version->image);
        if (std::ranges::binary_search(starts_, start)) return;
        const std::string what = std::string(nameOf(fact)) + ": no function starts at " + hex(address);
        console_.log(what);
        if (game.row(fact).isCore) why += (why.empty() ? "" : ", ") + what;
        else game.missing.set(static_cast<uint32_t>(fact));
    };
    eachFact(Kind::Routine, game, [&](Fact fact, const FactRow& row) { check(fact, row.address); });
    eachFact(Kind::Native, game, [&](Fact fact, const FactRow& row) { if (!game.found.contains(fact)) check(fact, row.address); });
    eachFact(Kind::Slot, game, [&](Fact fact, const FactRow& row) { check(fact, row.extra); });
    return why.empty();
}

bool Inspector::checkData(Game& game, std::string& why) {
    eachFact(Kind::Datum, game, [&](Fact fact, const FactRow& row) {
        const uint64_t at = game.at(fact);
        if (std::ranges::any_of(data_, [&](const Range& r) { return at >= r.start && at + 8 <= r.end; })) return;
        const std::string what = std::string(nameOf(fact)) + " at " + hex(row.address) + " is not in the game's data";
        console_.log(what);
        if (row.isCore) why += (why.empty() ? "" : ", ") + what;
        else game.missing.set(static_cast<uint32_t>(fact));
    });
    return why.empty();
}

}
