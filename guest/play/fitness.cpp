// How fit Jason and Lucia are: the same record that the phone shows, with levels, weight and meals. The game's scripts keep it in
// their own memory, so it is looked for there once, and each time it is used everything about it is checked again.
#include "menu.h"
#include "player.h"

namespace chancla {

int player::fitWho, player::staysFit, player::staysFed;
constexpr const char* const player::fitNames[] = {"The one I play", "Jason", "Lucia"};

namespace {

using namespace player;

struct Person { const char* name; uint32_t owner, stats; };
constexpr Person people[] = {{"Jason", 0x072b3ff4, 0x25350e5c}, {"Lucia", 0xd058819f, 0xb3634b85}};
constexpr int lucia = 1, nobody = -1;
// kind: of what a level asks for. timer: when training has to come again, or the level falls.
struct Skill { const char* name; uint32_t at, stat; int kind, timer; };
constexpr Skill skills[] = {{"Strength", 0x14, 0xba36579a, 1, 1}, {"Cardio", 0x20, 0x151fa137, 0, 0}, {"Focus", 0x2c, 0xe391e9e5, 3, -1}};
constexpr int strength = 0, cardio = 1, usualTop = 3; // levels count from 0
constexpr int topOf(int who, int skill) { return who == lucia && skill == strength ? 4 : usualTop; } // she has one more
enum Place : uint32_t { bodyType = 4, weightTier = 8 };       // of the record
enum Rank : int { health, stamina, focus = 3, weight = 14, muscles = 29, mostHealth, mostStamina, mostFocus = 33 }; // the game's numbers. 24 to 27: how fast they come back
constexpr const char* weightNames[] = {"Slim", "Normal", "Heavy", "Very heavy"};
constexpr uint32_t hour = 3600, redress = 6, meal = 9;

struct Memory {
    uint64_t start = 0, size = 0;
    Memory() {
        if (!known(Fact::FitnessMemory)) return;
        const uint64_t s = at<uint64_t>(live(Fact::FitnessMemory)), n = at<uint64_t>(live(Fact::FitnessMemory) + 0x38);
        if (isPointer(s) && n >= 0x10000 && n <= 0x8000000) start = s, size = n;
    }
    bool has(uint64_t place, uint64_t bytes) const { return start && place >= start && place - start <= size - bytes; }
};

// What the game knows of one of them, good for this frame.
class Record {
public:
    explicit Record(int who);
    explicit operator bool() const { return data_ != 0; }
    int who() const { return who_; }
    int get(uint32_t place) const { return at<int>(data_ + place); }
    void set(uint32_t place, int v) const { putAt(data_ + place, v); }
    int level(int skill) const { return get(skills[skill].at); }
    bool isHeld() const { return at<uint32_t>(object_ + 0x58) != 0; } // by a mission
    uint32_t now() const { return at<uint32_t>(object_ + 0x60); }
    void eaten() const { putAt<uint8_t>(object_ + 0x81, 0); }
    // The times of this person: each a pair of when and what. 0: there is none of this kind.
    uint64_t time(int kind, bool make = false) const;

private:
    int who_;
    uint64_t object_ = 0, data_ = 0;
};
constinit uint64_t objects[2] = {};

bool isObjectOf(int who, uint64_t place) { return at<uint32_t>(place + 0x0c) == people[who].owner && at<uint32_t>(place + 0x14) == people[who].stats; }

Record::Record(int who) : who_(who) {
    const Memory m;
    if (who == nobody || !objects[who]) return;
    const uint64_t object = objects[who], data = m.has(object, 0x90) && isObjectOf(who, object) ? at<uint64_t>(object + 0x50) : 0;
    if (!m.has(data, 0x80) || at<uint32_t>(data + 8) != people[who].owner) { // another save was loaded
        objects[who] = 0;
        return;
    }
    object_ = object, data_ = data + 8;
    for (int s = 0; s < size(skills); s++)
        if (data_ && (level(s) < 0 || level(s) > topOf(who, s))) data_ = 0;
    if (data_ && (get(weightTier) < 0 || get(weightTier) >= size(weightNames))) data_ = 0;
}

uint64_t Record::time(int kind, bool make) const {
    const Memory m;
    const uint64_t list = at<uint64_t>(data_ + 0x68), room = m.has(list, 0x18) ? at<uint64_t>(list + 8) : 0;
    if (!m.has(room, 0x28)) return 0;
    const uint32_t count = at<uint32_t>(list + 0x10), most = at<uint32_t>(room + 8);
    if (count > most || most > 64 || !m.has(room, 0x28 + 8ull * most)) return 0;
    for (uint32_t i = 0; i < count; i++)
        if (at<int>(room + 0x28 + 8ull * i + 4) == kind) return room + 0x28 + 8ull * i;
    if (!make || count == most) return 0;
    const uint64_t place = room + 0x28 + 8ull * count;
    putAt<uint32_t>(place, 0), putAt<int>(place + 4, kind), putAt(list + 0x10, count + 1);
    return place;
}

// A part of the memory in each frame, until both are found.
uint64_t searched, askedAt, nextSearch;
int passes;
void search(uint64_t ms) {
    constexpr uint64_t atOnce = 0x80000;
    const Memory m;
    if ((objects[0] && objects[1]) || !m.start || ms < nextSearch) return;
    const uint64_t last = m.size - 0x90, end = least(searched + atOnce, last);
    for (uint64_t i = searched; i <= end; i += 16)
        for (int who = 0; who < size(people); who++)
            if (!objects[who] && isObjectOf(who, m.start + i)) {
                objects[who] = m.start + i;
                if (const Record r(who); r) report("training: found ", people[who].name);
            }
    searched = end == last ? 0 : end;
    if (!searched) passes++, nextSearch = ms + 2000;
}

int playedNow() {
    const auto hash = native<uint32_t>(Fact::CharacterNow, 0);
    for (int i = 0; i < size(people); i++)
        if (people[i].owner == hash) return i;
    return nobody;
}
int chosen() { return fitWho ? fitWho - 1 : playedNow(); }
// Whoever shows a number of it also keeps the search going.
Record look() {
    askedAt = nowMs();
    return Record(chosen());
}
const char* whyNot() { return chosen() == nobody ? "only as Jason or Lucia" : passes ? "not found in this game" : "one moment, still looking"; }

// ---- ranks: the character has them, and the body that stands there has its own copy
bool isRank(int v) { return v >= 0 && v <= 1000; }
int rankOf(int who, int which) { return native<int>(Fact::CharacterRank, native<int>(Fact::CharacterId, people[who].owner), which); }
void setRank(int who, int which, int to) {
    native(Fact::CharacterRankSet, native<int>(Fact::CharacterId, people[who].owner), which, to);
    if (who == playedNow()) native(Fact::BodyRankSet, powers::now().player, which, to);
}
// The most there can be. What was missing from it before is missing from the new one too, as the game does it. Not so with focus:
// it is full afterwards.
bool setMost(int who, int which, int to) {
    const int under = which == mostHealth ? health : which == mostStamina ? stamina : focus, id = native<int>(Fact::CharacterId, people[who].owner);
    const Handle me = powers::now().player;
    const bool isMe = who == playedNow();
    const int before = rankOf(who, which), filled = rankOf(who, under), ownBefore = isMe ? native<int>(Fact::BodyRank, me, which) : 0, ownFilled = isMe ? native<int>(Fact::BodyRank, me, under) : 0;
    if (!isRank(before) || (!before && which != mostFocus) || !isRank(filled) || !isRank(ownBefore) || !isRank(ownFilled)) return false;
    setRank(who, which, to);
    const auto moved = [&](int most_, int now, int newMost) { return clamp(static_cast<float>(newMost - (which == mostFocus ? 0 : most(0, most_ - now))), 0, static_cast<float>(newMost)); };
    const int is = rankOf(who, which);
    native(Fact::CharacterRankSet, id, under, static_cast<int>(moved(before, filled, is)));
    if (isMe) native(Fact::BodyRankSet, me, under, static_cast<int>(moved(ownBefore, ownFilled, native<int>(Fact::BodyRank, me, which))));
    return is != before;
}

// ---- the bar of focus: looked at before and after, so that it shows on the screen and in the log whether it became longer
struct Bar { uint64_t since; int who; float before; };
Bar bar;
float barLength() {
    if (!have<Fact::FocusAmount, Fact::FocusMeter>()) return 0;
    const Handle me = powers::now().player;
    float longest = 0;
    for (int i = 0; i < 2; i++) native(Fact::FocusMeter, me, i, 1.0f), longest = most(longest, native<float>(Fact::FocusAmount, me, i));
    return longest;
}
bool setBar(int who, int to) {
    const bool isMe = who == playedNow();
    if (isMe) bar = {powers::now().ms, who, bar.since ? bar.before : barLength()};
    return setMost(who, mostFocus, to);
}
// A test build pulled the focus of whoever was played far below its most. It comes back as soon as somebody looks at the training.
void mendFocus() {
    static bool isMended[size(people)];
    const int who = playedNow();
    if (who == nobody || isMended[who]) return;
    isMended[who] = true;
    const Handle me = powers::now().player;
    const int full = rankOf(who, mostFocus);
    constexpr int all[] = {focus, 27, 28, mostFocus};
    for (const int which : all) {
        char room[40];
        Text t(room);
        t << people[who].name << " has " << rankOf(who, which) << ", the body " << native<int>(Fact::BodyRank, me, which) << ", number ";
        report("training: ", t.c_str(), which);
    }
    if (isRank(full) && (rankOf(who, focus) < full || native<int>(Fact::BodyRank, me, focus) < full)) setRank(who, focus, full), report("training: focus was filled up to ", "", full);
}
void watchBar(const Now& n) {
    if (!bar.since || n.ms - bar.since < 600) return;
    const Bar b = bar;
    bar = {};
    if (b.who != playedNow()) return;
    const float after = barLength();
    char room[32];
    Text t(room);
    t.tenths(b.before) << " > ";
    t.tenths(after);
    report("training: most focus and the bar ", t.c_str(), rankOf(b.who, mostFocus));
    say("Focus bar", t.c_str());
}

constexpr int weightOf(int tier) { return 40 + 20 * tier; }
int beforeSteroids = nobody; // the strength she had
bool hasOneBody(const Record& r) { return r.who() == lucia && r.level(strength) > usualTop; } // whatever she weighs

void setLevel(const Record& r, int skill, int to) {
    const Skill& s = skills[skill];
    const int who = r.who(), from = r.level(skill);
    if (from == to) return;
    r.set(s.at, to), r.set(s.at + 4, 0);
    if (s.timer >= 0) r.set(s.at + 8, 0);
    native(Fact::FitnessTold, people[who].stats, s.stat, to);
    if (skill == strength) {
        constexpr int look[] = {40, 60, 80, 90, 100};
        r.set(bodyType, least(16, 4 * to + r.get(weightTier)));
        if (who == lucia) beforeSteroids = to > usualTop ? from : nobody;
        setRank(who, muscles, who != lucia && to == usualTop ? 100 : look[to]);
        if (who == lucia && (from > usualTop) != (to > usualTop)) setRank(who, weight, weightOf(hasOneBody(r) ? 0 : r.get(weightTier)));
    }
    // Each level comes with ten more, except her special one.
    const int steps = least(to, usualTop) - least(from, usualTop), which = skill == strength ? mostHealth : skill == cardio ? mostStamina : mostFocus;
    const int most_ = static_cast<int>(clamp(static_cast<float>(rankOf(who, which) + 10 * steps), 10, 1000));
    if (which == mostFocus) setBar(who, most_);
    else if (steps) setMost(who, which, most_);
    char room[64];
    Text t(room);
    t << people[who].name << ", " << s.name << " from " << from + 1 << " to " << to + 1;
    report("training: ", t.c_str());
}

// As if they had just trained.
void train(const Record& r) {
    for (int skill = strength; skill <= cardio; skill++) {
        struct Rules { int unknown[2], points, hours; };
        alignas(16) static uint32_t isThere[4];
        isThere[0] = 0;
        const auto rules = native<uint64_t>(Fact::FitnessRules, people[r.who()].owner, skills[skill].kind, r.level(skill), &isThere[0]);
        const int hours = isThere[0] & 0xff && isPointer(rules) ? at<int>(rules + offsetof(Rules, hours)) : 0;
        if (hours <= 0 || hours > 10000) continue; // nothing to lose on this level
        if (const uint64_t t = r.time(skills[skill].timer, true)) putAt<uint32_t>(t, r.now() + static_cast<uint32_t>(hours) * hour);
    }
}
void feed(const Record& r) {
    const uint64_t t = r.time(meal);
    if (!t) return;
    const uint32_t now = r.now();
    if (now - at<uint32_t>(t) > 12 * hour) putAt<uint32_t>(t, now); // they get hungry after 28
    r.eaten();
}

// ---- the new body: the game dresses it when it changes to a character, also to the one that stands there already
uint64_t changing;
bool isStopped;
void change(const Now& n) {
    constexpr int onlyTheCamera = 7; // is still on its way: the rest can be left out
    const bool goes = native<bool>(Fact::SwitchGoes);
    if (goes && !isStopped && known(Fact::SwitchStop) && (native<int>(Fact::SwitchStage) == onlyTheCamera || n.ms - changing > 20000)) isStopped = true, native(Fact::SwitchStop);
    if (goes && n.ms - changing < 40000) return;
    changing = 0;
    const Record r(playedNow());
    const bool waits = r && r.time(redress);
    report(waits ? "training: the new body waits" : "training: the new body is there");
    say("Your body", waits ? "changes when you sleep" : "as trained");
}

uint64_t next_;
void frame(const Now& n) {
    search(n.ms);
    watchBar(n);
    if (!n.isDead) mendFocus();
    if (changing) change(n);
    if (n.ms < next_ || n.isDead) return;
    next_ = n.ms + 1000;
    for (int who = 0; who < size(people); who++) {
        const Record r(who);
        if (!r) continue;
        if (staysFit) train(r);
        if (staysFed && !r.isHeld()) feed(r);
    }
}

}

const Power fitnessPower = {"Training", [] { return staysFit || staysFed || changing || bar.since || (askedAt && powers::now().ms - askedAt < 1000); }, frame, [] { return staysFit = staysFed = 0, bar = {}, true; }};

void player::spinSkill(int skill, int by) {
    const Record r = look();
    if (!r) return say(skills[skill].name, whyNot());
    const int to = r.level(skill) + by;
    if (to >= 0 && to <= topOf(r.who(), skill)) setLevel(r, skill, to);
}
void player::tellSkill(int skill, Text& out) {
    const Record r = look();
    if (!r) return void(out << '-');
    out << r.level(skill) + 1 << tr(" of ") << topOf(r.who(), skill) + 1;
}
// Her special strength is the body that the game gives her with the steroids. Jason has none of that kind.
void player::takeSteroids(int) {
    constexpr const char* what = "Steroids";
    const Record r = look();
    if (chosen() != nobody && chosen() != lucia) return say(what, "only Lucia has this body");
    if (!r) return say(what, whyNot());
    if (changing) return say(what, "one moment");
    const bool takes = !hasOneBody(r);
    setLevel(r, strength, takes ? usualTop + 1 : beforeSteroids != nobody ? beforeSteroids : usualTop);
    say(what, takes ? "on" : "off");
    if (r.who() == playedNow()) showBody();
}
void player::tellSteroids(int, Text& out) {
    const Record r = look();
    out << (r.who() != lucia || !r ? "-" : hasOneBody(r) ? "On" : "Off");
}
void player::spinWeight(int, int by) {
    const Record r = look();
    if (!r) return say("Weight", whyNot());
    const int to = r.get(weightTier) + by;
    if (to < 0 || to >= size(weightNames)) return;
    r.set(weightTier, to), r.set(bodyType, least(16, 4 * r.level(strength) + to));
    setRank(r.who(), weight, weightOf(hasOneBody(r) ? 0 : to));
    if (hasOneBody(r)) say("Weight", "no change with steroids");
    report("training: weight of ", people[r.who()].name, to + 1);
}
void player::tellWeight(int, Text& out) {
    const Record r = look();
    out << (r ? tr(weightNames[r.get(weightTier)]) : "-");
}
static int mostOf(int which) { return which == 0 ? mostHealth : which == 1 ? mostStamina : mostFocus; }
void player::spinMost(int which, int by) {
    constexpr const char* names[] = {"Most health", "Most stamina", "Most focus"};
    const char* const what = names[which];
    const int who = chosen(), rank = mostOf(which);
    if (who == nobody) return say(what, whyNot());
    const int now = rankOf(who, rank), to = now / 10 * 10 + 10 * by;
    if (to < 10 || to > 500) return;
    if (!(rank == mostFocus ? setBar(who, to) : setMost(who, rank, to))) say(what, "the game does not take it");
}
void player::tellMost(int which, Text& out) {
    const int who = chosen();
    if (who == nobody) return void(out << '-');
    out << rankOf(who, mostOf(which));
}
void player::trainAll() {
    const Record r = look();
    if (!r) return say("Everything to the top", whyNot());
    for (int s = 0; s < size(skills); s++) setLevel(r, s, topOf(r.who(), s));
    say(people[r.who()].name, "fully trained");
}
void player::showBody() {
    constexpr const char* what = "Your body";
    const Now& n = powers::now();
    const int who = playedNow();
    askedAt = nowMs();
    const Record r(who);
    if (changing) return;
    if (!r) return say(what, who == nobody ? "only as Jason or Lucia" : whyNot());
    if (n.inMission || n.inScene || r.isHeld()) return say(what, "finish the mission first");
    if (n.car) return say(what, "get out first");
    if (native<bool>(Fact::SwitchGoes) || !r.time(redress, true)) return say(what, "not right now");
    struct alignas(16) Switch { Vec from, to; uint64_t model, unused; float heading; uint32_t indoors; uint64_t flags; };
    static_assert(sizeof(Switch) == 64);
    static Switch s;
    s = {n.place, n.place, n.body.model(), 0, 2 * pi, 0, 0}; // a whole turn: no heading of its own
    native(Fact::SwitchStart, reinterpret_cast<uint32_t*>(&s));
    changing = n.ms, isStopped = false;
    report("training: a new body, its number: ", people[who].name, r.get(bodyType));
    say(what, "one moment");
}

}
