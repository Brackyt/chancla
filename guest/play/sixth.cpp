// Police at six stars. The player has a number of stars, and the search of the police has its own copy of it. Everything the
// police do goes by the copy: who comes, how many, and what they do next. With 5 there they do all of it, with 6 nobody new
// comes. So while the player has six, the search has five.
//
// The game's own stars on the screen come from a script, and that one asks for the stars of the search. It is told six: only
// in what the script was given, after the game has written it there.
//
// The game writes its copy anew with each crime, so for a moment it can be 6. For that moment:
//   - from a number of stars on, 6, the game sends nobody new. A 0 in its place means never
//   - up to a number of stars, 5, a search may ask for more. It is 6 then
//   - the list of what the police do has conditions: whether the stars of the search are between a lowest and a highest
//     number. Where the highest one is 5, it is 6 then. Only conditions of exactly that kind are changed. The way back goes
//     through the list again, so nothing is written to a place that the game has given up since
#include "menu.h"
#include "player.h"

namespace chancla {

namespace {

constexpr int last = 5, mostChanged = 512, mostRows = 2048;
uint64_t changed_[mostChanged];
int count_;
bool isOpen_;

// A number of the game that is another one for a while. Only from the value that is known, and only back from ours.
struct Number {
    Fact fact;
    int usual, ours;
    void open() const { if (game<int>(fact) == usual) gameSet<int>(fact, ours); }
    void close() const { if (known(fact) && game<int>(fact) == ours) gameSet<int>(fact, usual); }
};
constexpr Number nobodyFrom = {Fact::PoliceNobodyFrom, 6, 0}, moreUpTo = {Fact::PoliceMoreUpTo, 5, 6};

struct List {
    uint64_t first = 0;
    int count = 0;
};
List list(uint64_t from, uint64_t first, uint64_t count) {
    if (!isPointer(from)) return {};
    const List l = {at<uint64_t>(from + first), at<uint16_t>(from + count)};
    return isPointer(l.first) && l.count <= mostRows ? l : List();
}

// Goes through the whole list, and gives every condition about stars to `each`.
template <class Each> class Walk {
public:
    explicit Walk(Each each) : each_(each) {}

    void all() {
        const uint64_t top = game<uint64_t>(Fact::PoliceAnswers);
        rows(list(top, 0x168, 0x170), 0x88, [&](uint64_t answer) {
            turns(list(answer, 0x18, 0x20));
            rows(list(answer, 0x28, 0x30), 0x38, [&](uint64_t s) { stage(s); });
        });
        // The same things under a name of their own, for more than one answer.
        rows(list(top, 0x128, 0x130), 0x10, [&](uint64_t named) { turns(list(at<uint64_t>(named + 8), 0, 8)); });
        rows(list(top, 0x140, 0x148), 0x10, [&](uint64_t named) { stage(at<uint64_t>(named + 8)); });
        rows(list(top, 0x158, 0x160), 0x10, [&](uint64_t named) { unit(at<uint64_t>(named + 8)); });
        rows(list(top, 0x110, 0x118), 0x18, [&](uint64_t named) { units(list(named, 8, 0x10)); });
    }

private:
    template <class Do> static void rows(List l, uint64_t size, Do what) {
        for (int i = 0; i < l.count; i++) what(l.first + size * static_cast<uint64_t>(i));
    }
    void turns(List l) { rows(l, 0x10, [&](uint64_t turn) { condition(at<uint64_t>(turn + 8), 0); }); }
    void units(List l) { rows(l, 0x78, [&](uint64_t u) { unit(u); }); }
    void unit(uint64_t u) { if (isPointer(u)) condition(at<uint64_t>(u + 0x50), 0); }
    void stage(uint64_t s) { if (isPointer(s)) turns(list(s, 0x20, 0x28)), units(list(s, 0x10, 0x18)); }
    void condition(uint64_t c, int depth) {
        if (!isPointer(c) || depth > 6) return;
        const uint64_t kind = at<uint64_t>(c);
        if (kind == live(Fact::StarsBetween)) return each_(c);
        if (kind == live(Fact::AllOf) || kind == live(Fact::AnyOf))
            rows(list(c, 0x10, 0x18), 8, [&](uint64_t inner) { condition(at<uint64_t>(inner), depth + 1); });
    }

    Each each_;
};
template <class Each> void walk(Each each) { Walk<Each>(each).all(); }

constexpr uint64_t lowest = 0x18, highest = 0x1c;

bool isOurs(uint64_t c) {
    for (int i = 0; i < count_; i++)
        if (changed_[i] == c) return true;
    return false;
}

bool canSixth() { return have<Fact::PoliceNobodyFrom, Fact::PoliceMoreUpTo, Fact::PoliceAnswers, Fact::StarsBetween, Fact::AllOf, Fact::AnyOf, Fact::PoliceNow, Fact::PlayerRecord>(); }

// The search for the player: found the way the game finds it. 0 when there is none.
constexpr uint64_t searchOfPlayer = 0x56c0, starsOfSearch = 0xb214, numberOfSearch = 0x2c2c;
uint64_t shownAsSix; // 1 + the number of the search that scripts are told six stars about, 0: none
uint64_t searchFor(const Now& n) {
    if (!known(Fact::PoliceNow) || !known(Fact::PlayerRecord) || !n.body) return 0;
    const uint64_t record = routine<uint64_t(uint32_t)>(Fact::PlayerRecord)(n.body.id()), all = game<uint64_t>(Fact::PoliceNow);
    if (!isPointer(record) || !isPointer(all)) return 0;
    constexpr uint32_t place = 0x1ffff;
    const uint32_t handle = at<uint32_t>(record + searchOfPlayer), used = at<uint32_t>(all + 0x28);
    const uint64_t first = at<uint64_t>(all), marks = at<uint64_t>(all + 0x20);
    if ((handle & place) == place || !isPointer(first) || !isPointer(marks) || (handle & place) >= at<uint32_t>(all + 0xc)) return 0;
    const uint32_t mark = at<uint32_t>(marks + 4 * uint64_t{handle & place});
    if ((mark ^ handle) > place || (mark & used) != used) return 0;
    const uint64_t search = first + uint64_t{at<uint32_t>(all + 8)} * (handle & place);
    const int has = isPointer(search) ? at<int>(search + starsOfSearch) : -1;
    return has >= 0 && has <= 6 ? search : 0;
}

}

// Again and again while there are six: the numbers could be read anew. The list is changed once.
bool player::openSixth() {
    if (!canSixth()) return false;
    nobodyFrom.open(), moreUpTo.open();
    const bool come = game<int>(Fact::PoliceNobodyFrom) == 0 || game<int>(Fact::PoliceNobodyFrom) > 6;
    if (isOpen_) return come;
    isOpen_ = true, count_ = 0;
    walk([](uint64_t c) {
        const int from = at<int>(c + lowest);
        if (at<int>(c + highest) != last || from < 0 || from > last || count_ >= mostChanged) return;
        changed_[count_++] = c;
        putAt<int>(c + highest, 6);
    });
    report("police list, now up to 6: ", "", count_);
    return come;
}

void player::closeSixth() {
    if (!isOpen_) return;
    nobodyFrom.close(), moreUpTo.close();
    int back = 0;
    walk([&](uint64_t c) {
        if (at<int>(c + highest) == 6 && isOurs(c)) putAt<int>(c + highest, last), back++;
    });
    isOpen_ = false, count_ = 0;
    post(shownAsSix, uint64_t{0});
    report("police list, back to 5: ", "", back);
}

// The player keeps six, and the police do what they do at five.
void player::holdSixth(const Now& n) {
    const uint64_t search = isOpen_ ? searchFor(n) : 0;
    post(shownAsSix, search ? uint64_t{at<uint32_t>(search + numberOfSearch)} + 1 : uint64_t{0});
    if (search && at<int>(search + starsOfSearch) == 6) putAt<int>(search + starsOfSearch, last);
}

// A script has just been told about a search. Its three arguments lie right before the answer: which search, where to write, and
// a switch. With 1 as the answer the game has written there. Runs on the threads of the scripts, several at once.
extern "C" void chancla_after_law(uint64_t, uint64_t, uint64_t, const uint64_t* answer) {
    constexpr uint64_t starsInAnswer = 0x4c;
    const uint64_t shown = peek(shownAsSix);
    if (!shown || !answer || answer[0] != 1 || static_cast<uint32_t>(answer[-3]) != static_cast<uint32_t>(shown - 1)) return;
    const uint64_t to = answer[-2];
    if (!isPointer(to) || at<int>(to + starsInAnswer) != last) return;
    putAt<int>(to + starsInAnswer, last + 1);
}

}
