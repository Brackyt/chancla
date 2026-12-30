// Is this a game we know, and is everything where we think it is? Only reads.
#pragma once
#include <bitset>
#include <map>
#include <string>

#include "console.h"
#include "version.h"

namespace chancla {

struct Game {
    int pid = 0;
    std::string title;
    uint64_t base = 0;
    const Version* version = nullptr;
    std::bitset<factCount> missing; // options that are not where they should be: they are greyed out in the menu
    bool isHidden = false;          // its code can be run, but neither read nor changed: an official copy on some firmwares
    bool isCallFree = false;        // the call that brings us our frames is the game's own
    uint64_t oldLink = 0;           // a build of ours is in there that has lost its loader: where its Link is

    std::map<Fact, uint64_t> found; // natives that were not at their place, but are somewhere else

    uint64_t at(Fact fact) const {
        const auto f = found.find(fact);
        return f != found.end() ? f->second : version->live(row(fact), base);
    }
    uint64_t usable(Fact fact) const { return missing[static_cast<uint32_t>(fact)] ? 0 : at(fact); }
    const FactRow& row(Fact fact) const { return version->rows[static_cast<uint32_t>(fact)]; }
};

enum class Verdict {
    Good,
    Starting, // not everything is loaded yet: ask again
    Closed,
    Unknown,  // another version
    Wrong,    // the right version by its size, but something is not in its place
    Occupied, // another tool is in one of our places
    Ours,     // an older build of ours is
};

class Inspector {
public:
    explicit Inspector(Console& console) : console_(console) {}
    // `why` says in words what was found.
    Verdict inspect(Game& game, std::string& why);

private:
    Verdict lookAt(Game& game, std::string& why);
    bool checkNatives(Game& game, std::string& why);
    void searchNatives(Game& game, const std::vector<Fact>& lost);
    bool checkRoutines(Game& game, std::string& why);
    bool checkData(Game& game, std::string& why);
    Verdict checkCall(Game& game, std::string& why);
    Verdict checkSlots(Game& game, std::string& why);
    uint64_t linkBefore(int pid, uint64_t entry); // of our own code, 0 when it is somebody else's
    // The starts of all functions, from the table that the game carries for unwinding its stack.
    std::vector<uint32_t> functionStarts(const Game& game);

    Console& console_;
    std::vector<Range> data_;
    std::vector<uint32_t> starts_; // from the base
    int startsOf_ = 0;
};

const char* nameOf(Fact fact);

}
