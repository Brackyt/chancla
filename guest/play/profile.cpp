// The criminal profile of Jason and of Lucia. The game keeps one number for each of them: 0 and more is the best of four levels,
// and the further below, the worse. Apart from that it counts a stage for the one without a way back: at 3 nothing that they do
// changes their profile any more. Both are set by the game's own calls, and go into its save.
#include "menu.h"
#include "player.h"

namespace chancla {

int player::keepProfile;

namespace {

constexpr int noWayBack = 3;
struct Level { const char* name; int number; }; // number: as the game counts them
constexpr Level levels[] = {{"Professional", 7}, {"Hardened", 5}, {"Violent", 4}, {"Psycho", 2}};
constexpr int worst = size(levels) - 1, irredeemable = size(levels); // the last one is no level, but the stage without a way back
constinit float middle[size(levels)] = {}; // a number well inside each level
constinit int top[size(levels)] = {};      // the highest whole number of each
bool isKnown;

// The code that the game files the record of a character under. It is another one than that of CharacterNow. 0: as somebody else.
uint32_t whoNow() { return native<uint32_t>(Fact::ProfileOfNow); }
float numberOf(uint32_t who) { return native<float>(Fact::ProfileNumber, who); }
int stageOf(uint32_t who) { return native<int>(Fact::ProfileStage, who); }
int levelAt(uint32_t who, float number) {
    native(Fact::ProfileSet, who, number);
    return native<int>(Fact::ProfileLevel, who);
}

// Where one level ends and the next begins is in the game's data. So each limit is looked for, by asking for the level of
// numbers, and then the own number is put back: all in one go, before anybody else sees it.
bool learn(uint32_t who) {
    if (isKnown) return true;
    const float own = numberOf(who);
    int low = -1;
    while (low > -(1 << 20) && levelAt(who, static_cast<float>(low)) != levels[worst].number) low *= 2;
    isKnown = levelAt(who, static_cast<float>(low)) == levels[worst].number && levelAt(who, 0) == levels[0].number;
    for (int i = worst; isKnown && i > 0; i--) {
        int in = low, out = 0;
        while (out - in > 1) {
            const int half = in + (out - in) / 2;
            (levelAt(who, static_cast<float>(half)) <= levels[i].number ? in : out) = half;
        }
        top[i] = in;
        report("profile: up to ", levels[i].name, in);
    }
    for (int i = 1; i < worst; i++) middle[i] = static_cast<float>(top[i] + top[i + 1]) / 2;
    middle[worst] = static_cast<float>(top[worst]);
    native(Fact::ProfileSet, who, own);
    return isKnown;
}

int levelOf(uint32_t who) {
    if (stageOf(who) >= noWayBack) return irredeemable;
    const int number = native<int>(Fact::ProfileLevel, who);
    for (int i = 0; i <= worst; i++)
        if (levels[i].number == number) return i;
    return -1;
}

// The game tells a new profile on the screen when somebody does a deed that counts, not when the number is set. So where it has a
// list of deeds, a plain one of them takes the last small step into the new level. The list: groups of sixteen places, each
// group begins with a byte for every place, which is negative where there is nothing.
struct Deed { uint32_t id; float amount; uint32_t up, down, text, flags; uint64_t off; }; // off: where it says that it does not count
template <class See> void places(uint64_t table, uint32_t size, See see) {
    const uint32_t groups = at<uint32_t>(table);
    const uint64_t first = at<uint64_t>(table + 8);
    if (!isPointer(first) || groups > 4096) return;
    for (uint32_t i = 0; i < groups * 16; i++) {
        const uint64_t group = first + uint64_t{i / 16} * (16 + 16 * size);
        if (at<int8_t>(group + i % 16) >= 0) see(group + 16 + uint64_t{i % 16} * size);
    }
}
template <class See> void deeds(bool isForAll, See see) {
    const uint64_t all = game<uint64_t>(Fact::ProfileData), data = isPointer(all) ? at<uint64_t>(all + 0x140) : 0;
    if (!isPointer(data)) return;
    const uint32_t notNow = at<uint32_t>(all + 0x178);
    places(data, 0x18, [&](uint64_t kind) {
        if (isForAll && at<uint32_t>(kind) != 0xe4df46d5) return; // those that hold for everybody
        places(kind + 8, 0x1c, [&](uint64_t p) {
            const Deed d = {at<uint32_t>(p), at<float>(p + 4), at<uint32_t>(p + 8), at<uint32_t>(p + 12), at<uint32_t>(p + 16), at<uint32_t>(p + 20), p + 24};
            see(d, !at<uint8_t>(d.off) && !(d.flags & notNow));
        });
    });
}
constexpr uint32_t special = 0x2003f0; // these move the number in ways of their own, or not at all in the worst levels
Deed plainDeed(bool isWorse) {
    Deed best = {};
    const auto size = [](const Deed& d) { return d.amount < 0 ? -d.amount : d.amount; };
    deeds(true, [&](const Deed& d, bool counts) {
        if (!counts || d.up || d.down || d.flags & special || (isWorse ? d.amount > -1 : d.amount < 1)) return;
        // One that has words for the screen, and of those the smallest.
        if (!best.id || (d.text && !best.text) || (!d.text == !best.text && size(d) < size(best))) best = d;
    });
    return best;
}
void tell(uint32_t who, bool isWorse, float from) {
    if (!have<Fact::ProfileDeed, Fact::ProfileData>()) return;
    const Deed d = plainDeed(isWorse);
    if (!d.id) return report("profile: no deed to tell it with");
    native(Fact::ProfileSet, who, from);
    const int before = native<int>(Fact::ProfileLevel, who);
    native(Fact::ProfileDeed, who, d.id, Handle{});
    char room[64];
    Text line(room);
    line.hex(d.id) << ", level " << before << " to " << native<int>(Fact::ProfileLevel, who);
    report("profile: told with ", line.c_str());
}

const char* nameOf(int level) { return level == irredeemable ? "Irredeemable" : levels[level].name; }

// Whether what makes it worse counts at all. The game asks that of a deed before anything else, and only looks at the lowest bit:
// the one above it tells ours from those that are off by themselves. So nothing falls, and nothing of it is shown.
constexpr uint8_t offByUs = 3;
bool areOff;
uint64_t offAt;
void badDeeds(bool count) {
    int changed = 0;
    deeds(false, [&](const Deed& d, bool) {
        const uint8_t is = at<uint8_t>(d.off);
        if (count ? is != offByUs : is || !(d.down || (!d.up && d.amount < 0))) return;
        putAt<uint8_t>(d.off, count ? 0 : offByUs), changed++;
    });
    if (changed) report(count ? "profile: bad deeds count again: " : "profile: bad deeds do not count: ", "", changed);
    areOff = !count, offAt = powers::now().ms;
}

// What must not get worse. Where the deeds are not known, and for what the story sets itself, the number is put back.
struct Kept { uint32_t who; float number; int stage; uint64_t ms; };
constinit Kept kept = {};

// A new level that the game has not told yet. Several quick steps are told as one: after the last of them, and from where the
// first began.
struct Untold { uint32_t who; int from, to; uint64_t ms; };
constinit Untold untold = {};
constexpr uint64_t quiet = 700; // ms without another step

void tellLater(const Now& n) {
    if (!untold.ms || n.ms - untold.ms < quiet) return;
    const Untold u = untold;
    untold = {};
    if (u.from == u.to || whoNow() != u.who || levelOf(u.who) != u.to) return;
    const float number = numberOf(u.who);
    if (areOff) badDeeds(true); // until the next frame
    // From just outside of the new level, so that the smallest deed leads into it.
    const bool isWorse = u.to > u.from || (u.from == irredeemable && u.to == worst);
    tell(u.who, isWorse, u.to == irredeemable ? number : static_cast<float>(top[isWorse ? u.to : u.to + 1]) + (isWorse ? 0.01f : 0));
    native(Fact::ProfileSet, u.who, number);
    kept = {};
}

void frame(const Now& n) {
    tellLater(n);
    if (!player::keepProfile) {
        if (areOff) badDeeds(true);
        kept = {};
        return;
    }
    if (!areOff || n.ms - offAt > 1000) badDeeds(false); // the game can load its list anew
    const uint32_t who = whoNow();
    if (!who) return;
    const float number = numberOf(who);
    const int stage = stageOf(who);
    const bool isSame = who == kept.who && n.ms - kept.ms < 2000; // after a pause it may be another save
    if (isSame && number < kept.number) {
        report("profile: kept from getting worse, in hundredths ", "", static_cast<int64_t>((kept.number - number) * 100));
        native(Fact::ProfileSet, who, kept.number);
    } else kept.number = number;
    if (isSame && stage > kept.stage) native(Fact::ProfileToStage, who, kept.stage);
    else kept.stage = stage;
    kept.who = who, kept.ms = n.ms;
}

}

const Power profilePower = {"Criminal profile", [] { return player::keepProfile || untold.ms; }, frame, [] {
                                player::keepProfile = 0, kept = {}, untold = {};
                                if (areOff) badDeeds(true);
                                return true;
                            }};

void player::spinProfile(int, int by) {
    constexpr const char* what = "Criminal profile";
    const uint32_t who = whoNow();
    const int now = who ? levelOf(who) : -1;
    if (now < 0) return say(what, "only as Jason or Lucia");
    if (!learn(who)) return problem("C1", what, "its levels are not where they should be");
    // Not round and round: nobody gets to the last one by going left from the first.
    const int next = now + by;
    if (next < 0 || next > irredeemable) return;
    const float number = middle[next < worst ? next : worst];
    if (next == irredeemable) native(Fact::ProfileToStage, who, noWayBack);
    else if (now == irredeemable) native(Fact::ProfileToStage, who, 0);
    native(Fact::ProfileSet, who, number);
    kept = {};
    report("profile: now ", nameOf(next), static_cast<int64_t>(number));
    if (levelOf(who) != next) return problem("C2", what, "the game did not take it");
    untold = {who, untold.ms && untold.who == who ? untold.from : now, next, powers::now().ms};
}
void player::tellProfile(int, Text& out) {
    const uint32_t who = whoNow();
    const int now = who ? levelOf(who) : -1;
    if (now < 0) return void(out << '-');
    out << nameOf(now);
}

}
