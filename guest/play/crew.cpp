// The people we brought: friends, bodyguards, copies of the player. Told what to do one by one, or all of them at once.
#include "aim.h"
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "parts.h"
#include "player.h"

namespace chancla {

int cast::fights = 2, cast::fightsPolice = 1, cast::guardCount = 3, cast::guardLook, cast::guardGun = 1, cast::guardSafe, cast::guardForm;
constexpr const char* const cast::fightNames[] = {"Nobody", "Who attacks us", "And who I aim at"};
constexpr const char* const cast::guardLooks[] = {"Private security", "Bodyguard", "Armored SWAT", "Light SWAT", "Penthouse security", "Security, woman", "Valentina's bodyguard", "Me"};
constexpr const char* const cast::guardGuns[] = {"Fists", "Pistol", "SMG", "Shotgun", "Rifle", "Machine gun", "Like mine"};
constexpr const char* const cast::formNames[] = {"Around me", "Behind me", "In front", "Side by side"};

namespace {

using namespace cast;

constexpr uint64_t lookKeys[] = {0x416be529f9324d33, 0x4c526f3bba2d8444, 0xe30935864a8fdb5a, 0xf3de794c9bfd8990, 0x0cf7d6e42b585a9f, 0x15f5fcd02a72293b, 0x93dc85e366c863a5};
constexpr uint32_t gunKeys[] = {0, 0x362c337e, 0x78f78bad, 0xf238661c, 0x298d4e30, 0xd1882243}, bareHands = 0xa2719263, emptyHands = 0x5595784f;
constexpr const char* jobNames[] = {"Follows me", "Bodyguard", "Stays there", "Walks around"};
constexpr const char* actNames[] = {"Nothing", "Techno", "Hip hop", "Cheer", "Hands up", "An animation"};
constexpr uint32_t clips[] = {0, joaat("ambient@scenarios@stand@dance@techno@high@male_a@average@base"), joaat("ambient@scenarios@stand@dance@hiphop@high@female_a@average@base"),
                              joaat("ambient@scenarios@stand@cheer@female_a@average@base")};
constexpr int mostOnes = 24, mostInCrew = 7, handsUp = 4, chosenAct = 5;
static_assert(size(guardLooks) == size(lookKeys) + 1 && size(guardGuns) == size(gunKeys) + 1);

struct One {
    Handle who;
    uint64_t model;
    int row; // in the list of people, -1: a copy of the player
    int job, act, outfit;
    uint32_t clip; // of the chosen animation
    uint32_t weapon;
    bool isHuman, isInCrew, isSafe, isDown, isFromStreet, isWithConvoy, wantsWeapon, wantsAct, wantsClothes, needsPlace;
    int clothesBy;
    uint32_t side; // that they came with
    Handle target;
    Duel duel;
    uint64_t next, lookAt, carSince;
    Vec ordered;
};
constinit One ones[mostOnes] = {};
int count, chosen; // 0: everybody, or 1 + the place in the list
uint64_t shownUntil, lookAt, seatsAt;
Handle boss; // the body of the player whom they know

const char* nameOf(const One& o) { return o.row < 0 ? "Your copy" : people.name(o.row); }
bool isAlone() { return chosen > 0 && chosen <= count; }
template <class Do> void each(Do what) {
    for (int i = 0; i < count; i++)
        if (!isAlone() || chosen == i + 1) what(ones[i]);
}
const One& first() { return ones[isAlone() ? chosen - 1 : 0]; }
void forget(int i);
void forgetLost() { // the game can take away anybody at any time
    for (int i = 0; i < count; i++)
        if (!exists(ones[i].who)) forget(i--);
}
bool hasAny() {
    forgetLost();
    shownUntil = nowMs() + 6000;
    return count > 0 || (say("Your people", "bring somebody first"), false);
}
void sayTo(const char* what) { isAlone() ? say(nameOf(first()), what) : say(count == 1 ? nameOf(first()) : "Everybody", what); }
int indexOf(Handle h) {
    for (int i = 0; i < count; i++)
        if (ones[i].who == h) return i;
    return -1;
}

void stopTasks(One& o) { native(Fact::TasksStop, o.who, 0, 0, 1, 1, 0), o.ordered = {}, o.next = 0; }
void leaveCrew(One& o) {
    if (o.isInCrew) native(Fact::CrewLeave, o.who), o.isInCrew = false;
}
void joinCrew(One& o) {
    int in = 0;
    for (int i = 0; i < count; i++) in += ones[i].isInCrew;
    if (!o.isHuman || o.isInCrew || in >= mostInCrew) return;
    const Handle crew = native<Handle>(Fact::Crew, powers::now().player);
    if (crew.low || crew.high) native(Fact::CrewJoin, o.who, crew), o.isInCrew = true;
}

void setJob(One& o, int job) {
    o.job = job, o.act = 0, o.wantsAct = false, o.target = {}, o.carSince = 0;
    if (o.isDown) return;
    stopTasks(o);
    if (job == follows || job == guards) joinCrew(o);
    else leaveCrew(o);
    // Whoever is calm does not run away from shots, and does only what we say.
    native(Fact::CalmPerson, o.who, job == guards || job == stays || (job == follows && !o.isInCrew));
    if (job == guards) {
        constexpr int neverFlees = 5, alsoUnarmed = 46, best = 2, middle = 1, keepsPlace = 1;
        native(Fact::KeepTask, o.who, true);
        if (const uint32_t side = native<uint32_t>(Fact::Side, powers::now().player)) native(Fact::SideSet, o.who, side, 0);
        native(Fact::CombatAttribute, o.who, neverFlees, true), native(Fact::CombatAttribute, o.who, alsoUnarmed, true);
        native(Fact::CombatAbility, o.who, best), native(Fact::CombatRange, o.who, middle), native(Fact::CombatMovement, o.who, keepsPlace), native(Fact::Accuracy, o.who, 70);
    }
    if (job == stays) native(Fact::StandStill, o.who, -1);
    if (job == walks) native(Fact::Wander, o.who, -1000.0f, 0);
}

void setSafe(One& o, bool on) {
    if (o.isSafe != on) native(Fact::SetInvincible, o.who, on), o.isSafe = on;
}

// Out of the list, in its order.
void forget(int i) {
    for (; i + 1 < count; i++) ones[i] = ones[i + 1];
    count--;
    if (chosen > count) chosen = 0;
}
void release(int i) {
    One& o = ones[i];
    if (exists(o.who)) {
        leaveCrew(o), setSafe(o, false);
        native(Fact::CalmPerson, o.who, false), native(Fact::KeepTask, o.who, false);
        if (o.side) native(Fact::SideSet, o.who, o.side, 0);
        if (!o.isDown) stopTasks(o), native(Fact::Wander, o.who, -1000.0f, 0);
    }
    forget(i);
}
void drop(int i) {
    One& o = ones[i];
    if (o.isFromStreet) return release(i); // not ours to take away
    if (exists(o.who)) leaveCrew(o), remove(o.who);
    forget(i);
}

One* add(Handle h, int row, int job) {
    if (count == mostOnes) return remove(h), say("Your people", "no room for more"), nullptr;
    keep(h);
    const Thing t = thingOf(h);
    One o = {};
    o.who = h, o.model = t.model(), o.row = row, o.isHuman = t.isHuman(), o.outfit = -1, o.side = native<uint32_t>(Fact::Side, h);
    if (!count) boss = powers::now().player;
    ones[count++] = o;
    setJob(ones[count - 1], job);
    return &ones[count - 1];
}

// ---------------------------------------------------------------- weapons: one after another
Handle arming;
uint64_t armingSince;
void giveWeapons(const Now& n) {
    int i = arming ? indexOf(arming) : -1;
    if (i < 0 || !ones[i].wantsWeapon || ones[i].isDown) {
        arming = {};
        for (i = 0; i < count && (!ones[i].wantsWeapon || ones[i].isDown); i++) {}
        if (i == count) return;
        arming = ones[i].who, armingSince = n.ms;
        if (!native<bool>(Fact::WeaponHas, arming, ones[i].weapon, 0, 0)) return player::giveTo(thingOf(arming), ones[i].weapon);
    }
    One& o = ones[i];
    if (native<bool>(Fact::WeaponHas, o.who, o.weapon, 0, 0)) {
        if (n.ms - armingSince < 250) return;
        player::equip(o.who, o.weapon);
        native(Fact::AmmoEndless, o.who, true);
        report("people: has the weapon now: ", nameOf(o));
    } else if (n.ms - armingSince > 4000) {
        problem("G2", nameOf(o), "the game gave them no weapon");
        o.weapon = 0;
    } else {
        return;
    }
    o.wantsWeapon = false, arming = {};
}
uint32_t inHand(Handle who) {
    alignas(16) static uint32_t weapon[4];
    weapon[0] = 0;
    native<bool>(Fact::WeaponHeld, who, &weapon[0], 0, 0);
    return weapon[0] == bareHands || weapon[0] == emptyHands ? 0 : weapon[0];
}
void want(One& o, uint32_t weapon) {
    if (!o.isHuman || !weapon) return;
    o.weapon = weapon, o.wantsWeapon = true;
}

// ---------------------------------------------------------------- fighting
// Whoever is aimed at has done nothing yet, so our side has nothing against them. This changes that, until it is over.
struct Prey { Handle who; uint32_t side; };
constinit Prey hunted[6] = {};
int huntedCount;
void spare(int i) {
    const Prey p = hunted[i];
    hunted[i] = hunted[--huntedCount];
    if (exists(p.who) && !native<bool>(Fact::IsDead, p.who, true) && p.side) native(Fact::SideSet, p.who, p.side, 0);
}
void hunt(Handle h) {
    for (int i = 0; i < huntedCount; i++)
        if (hunted[i].who == h) return;
    if (huntedCount == size(hunted)) spare(0);
    hunted[huntedCount++] = {h, native<uint32_t>(Fact::Side, h)};
    const uint32_t side = sideOf(prey);
    hate(native<uint32_t>(Fact::Side, powers::now().player), side);
    native(Fact::SideSet, h, side, 0);
}
bool isHunted(Handle h) {
    for (int i = 0; i < count; i++)
        if (ones[i].target == h) return true;
    return false;
}
void attack(One& o, Handle target) {
    if (o.isDown || o.act == handsUp || native<Handle>(Fact::CarOf, o.who, false)) return;
    o.target = target, o.act = 0;
    hunt(target); // before the order: against somebody they have nothing against they only point a gun
    engage(powers::now(), o.duel, o.who, target);
}
bool isGone(Handle h, const Vec& from) { return !exists(h) || native<bool>(Fact::IsDead, h, true) || (placeOf(h) - from).size() > 60; } // nobody is hunted through half the town

void fight(const Now& n) {
    for (int i = huntedCount - 1; i >= 0; i--)
        if (!isHunted(hunted[i].who)) spare(i);
    int guardsHere = 0;
    for (int i = 0; i < count; i++) {
        One& o = ones[i];
        guardsHere += o.job == guards && !o.isDown;
        if (!o.target) continue;
        if (isGone(o.target, n.place)) {
            o.target = {}, stopTasks(o);
            if (o.job == stays) native(Fact::StandStill, o.who, -1);
        } else if (!o.isDown && !native<Handle>(Fact::CarOf, o.who, false)) {
            watch(n, o.duel, o.who);
            if (n.ms > o.lookAt) o.lookAt = n.ms + 250, fightOn(n, o.duel, o.who, o.target, inHand(o.who), 30);
        }
    }
    if (!guardsHere || !fights || n.isDead) return;
    constexpr int mostThreats = 6;
    Handle threats[mostThreats];
    int found = 0;
    Handle aimed = {};
    if (fights == 2 && !n.car && (pad::held() & button::l2)) {
        static Handle seen;
        static uint64_t seenAt;
        Handle h = lookedAt(n, Kind::Person);
        if (h && (indexOf(h) >= 0 || !thingOf(h).isHuman() || native<bool>(Fact::IsDead, h, true))) h = {};
        if (h && n.inMission && !thingOf(h).isStreet() && !native<bool>(Fact::InCombat, h, n.player)) h = {}; // may be a friend in the story
        if (!(h == seen)) seen = h, seenAt = n.ms;
        if (h && n.ms - seenAt >= 100) { // not whoever the aim only passes
            threats[found++] = h, aimed = h;
            for (int i = 0; i < count; i++) // who is aimed at now counts more than the one before
                if (One& o = ones[i]; o.job == guards && !o.isDown && o.target && !(o.target == aimed)) o.target = {};
        }
    }
    static Near near[20];
    static int turn;
    turn++;
    const int close = nearest(Kind::Person, n.place, 60, near, size(near), [&](Thing t) { return t != n.body && t.isOut(); });
    for (int i = 0; i < close && found < mostThreats; i++) {
        const Handle h = handleOf(near[i].thing);
        if (!h || indexOf(h) >= 0) continue;
        const One& other = ones[turn % count];
        const bool isThreat = native<bool>(Fact::InCombat, h, n.player) || (!other.isDown && native<bool>(Fact::InCombat, h, other.who));
        if (!isThreat || native<bool>(Fact::IsDead, h, true) || (!fightsPolice && isPolice(near[i].thing))) continue;
        threats[found++] = h;
    }
    if (!found) return;
    int given = 0;
    for (int i = 0; i < count; i++)
        if (One& o = ones[i]; o.job == guards && !o.isDown && !o.target) {
            attack(o, aimed ? aimed : threats[given % found]), given++;
        }
}

// ---------------------------------------------------------------- at the player's side
Vec besideMe(int i, int all) {
    const auto k = static_cast<float>(i);
    switch (guardForm) {
    case 1: return {(static_cast<float>(i % 3) - 1) * 1.5f, -2.2f - static_cast<float>(i / 3) * 1.6f, 0};
    case 2: return {(static_cast<float>(i % 3) - 1) * 1.6f, 3 + static_cast<float>(i / 3) * 1.6f, 0};
    case 3: return {(i % 2 ? 1.0f : -1.0f) * (1.5f + static_cast<float>(i / 2) * 1.4f), 0, 0};
    default: {
        const float a = 2 * pi * (k + 0.5f) / static_cast<float>(most(all, 1));
        return {sine(a) * 2.6f, -cosine(a) * 2.6f, 0};
    }
    }
}

void intoSeat(const Now& n, One& o, bool atOnce) {
    if (!n.car || o.isDown || !o.isHuman || native<Handle>(Fact::CarOf, o.who, false)) return;
    const int seats = native<int>(Fact::CarSeats, n.carThing.model());
    int taken = 0; // by those who are on their way
    for (int i = 0; i < count; i++) taken += ones[i].carSince && &ones[i] != &o && !native<Handle>(Fact::CarOf, ones[i].who, false);
    for (int s = 0; s + 1 < least(seats, 4); s++) {
        if (s > 0 && cars::seatKind(n.car, s) == cars::Seat::Outside) continue; // holding on to the vehicle
        if (!native<bool>(Fact::CarSeatFree, n.car, s) || taken-- > 0) continue;
        o.target = {}, o.act = 0;
        if (atOnce) native(Fact::SeatIn, o.who, n.car, s);
        else native(Fact::CarEnter, o.who, n.car, -1, s, 2.0f, 1);
        o.carSince = n.ms;
        return;
    }
}

void goAlong(const Now& n) {
    int place = 0, all = 0, orders = 0;
    for (int i = 0; i < count; i++) all += ones[i].job == guards && !ones[i].isDown;
    const bool looksForSeats = n.ms > seatsAt && !n.inMission; // the story needs its seats
    if (looksForSeats) seatsAt = n.ms + 500;
    for (int i = 0; i < count; i++) {
        One& o = ones[i];
        if (o.isDown || o.job > guards) continue;
        const int mine = o.job == guards ? place++ : i;
        if (o.target || o.act) continue;
        const Handle car = native<Handle>(Fact::CarOf, o.who, false);
        const Vec at = placeOf(o.who);
        const float far = (at - n.place).size();
        if (n.car && looksForSeats && !car && o.isHuman) {
            if (!o.carSince) intoSeat(n, o, false);
            else if (n.ms - o.carSince > 8000 || far > 45) intoSeat(n, o, true);
        }
        if (n.car && (car || o.carSince)) continue;
        if (!n.car) o.carSince = 0;
        if (car) {
            if (n.ms > o.next) native(Fact::CarLeave, o.who, 0, 0), o.next = n.ms + 3000;
            continue;
        }
        if (n.ms < o.next || orders >= 3) continue;
        if (far > 90) {
            Vec to = n.place - ahead(n.heading) * 6 + beside(n.heading) * (static_cast<float>(i % 5) - 2);
            float ground;
            o.next = n.ms + 700;
            if (!surfaceBelow(to + Vec{0, 0, 2}, ground) || n.place.z - ground > 15) continue; // up in the air they do not follow
            to.z = ground + 1, setPlace(o.who, to);
             o.ordered = {}, orders++;
        } else if (o.job == guards) {
            const Vec by = besideMe(mine, all);
            const Vec to = n.place + beside(n.heading) * by.x + ahead(n.heading) * by.y;
            const float off = (to - at).flat();
            o.next = n.ms + 700;
            // While the player stands or strolls about they stay where they are, as long as that is near.
            const bool isCalm = n.velocity.flat() < 2 && far < 6;
            if (off < 2 || isCalm) {
                if (o.ordered.x != 0) native(Fact::StandStill, o.who, -1);
                o.ordered = {};
                continue;
            }
            // The first order lets the game do it. Who does not move then is always sent to the very place.
            if (o.ordered.x != 0 && !o.needsPlace && (o.ordered - at).size() < 0.7f) o.needsPlace = true, report("bodyguards: following does not work, sent to a place: ", nameOf(o));
            if (known(Fact::Follow) && !o.needsPlace) native(Fact::Follow, o.who, n.player, by, off > 9 ? 3.0f : 2.0f, -1, 1.5f, false, false, true, false, false), o.next = n.ms + 2500;
            else native(Fact::GoTo, o.who, to, off > 9 ? 3.0f : 2.0f, 0);
            o.ordered = at, orders++;
        } else if (!o.isInCrew && far > 4 && (o.ordered - n.place).size() > 1.5f) {
            // The crew follows by itself. Everybody else is told where to go, now and then.
            native(Fact::GoTo, o.who, n.place - ahead(n.heading) * 2 + beside(n.heading) * (static_cast<float>(i % 5) - 2), far > 9 ? 3.0f : 2.0f, 0);
            o.next = n.ms + 700, o.ordered = n.place, orders++;
        }
    }
}

// ---------------------------------------------------------------- dances
void startActs() {
    for (int i = 0; i < count; i++) {
        One& o = ones[i];
        if (!o.wantsAct || o.isDown) continue;
        if (o.act == handsUp) native(Fact::HandsUp, o.who, -1, Handle{}, -1, 0);
        else if (const uint32_t clip = o.act == chosenAct ? o.clip : clips[o.act]; clipReady(clip)) playClip(o.who, clip);
        else continue;
        o.wantsAct = false;
    }
}

// ---------------------------------------------------------------- copies of somebody
struct Zeros64 { uint64_t v[8]; };
uint32_t gunFor() { return guardGun < size(gunKeys) ? gunKeys[guardGun] : inHand(powers::now().player); }
// One on its way: the game gives a number at once, and may need some frames until the copy is in its list.
struct Copy {
    uint32_t number = 0; // 0: none
    uint64_t since = 0;
    int row = 0, job = 0;
    uint32_t weapon = 0;
    bool isSafe = false;
    Vec to;
    Handle from;
};
constinit Copy coming = {};
int copiesWanted;
uint64_t copyAt;

bool copy(Handle who, int row, int job, uint32_t weapon, bool isSafe) {
    if (coming.number) return say("Copy", "one moment"), false;
    if (count == mostOnes) return say("Copy", "no room for more"), false;
    const Thing from = thingOf(who);
    if (!from) return false;
    int number;
    {
        const Locked lock;
        const Calling calling(Fact::PersonClone);
        number = routine<int(uint64_t, int, int, int, int, int, Zeros64)>(Fact::PersonClone)(from.address(), 0, 0, 0, 0, 6, Zeros64{});
    }
    if (number == -1 || !number) return problem("K1", "Copy", "the game refused"), false;
    const Now& n = powers::now();
    const float side = count % 2 ? 1.6f : -1.6f;
    coming = {static_cast<uint32_t>(number), n.ms, row, job, weapon, isSafe, placeOf(who) + beside(n.heading) * (side + side * static_cast<float>(count / 2) * 0.4f), who};
    return true;
}
void copyCame(const Now& n) {
    if (!coming.number) return;
    const Thing made = Things(Kind::Person).byId(coming.number);
    const Handle h = made && made != thingOf(coming.from) ? handleOf(made) : Handle{};
    if (!h) {
        if (n.ms - coming.since > 1500) coming.number = 0, copiesWanted = 0, problem("K2", "Copy", "it was made, but is not found");
        return;
    }
    coming.number = 0;
    setPlace(h, coming.to);
    One* const o = add(h, coming.row, coming.job);
    if (!o) return;
    want(*o, coming.weapon), setSafe(*o, coming.isSafe);
    report("copy: is there, ms after the order: ", "", static_cast<int64_t>(n.ms - coming.since));
}

// ----------------------------------------------------------------
void frame(const Now& n) {
    forgetLost();
    if (boss != n.player) { // another body, or another character: they get to know the new one
        boss = n.player;
        for (int i = 0; i < count; i++) {
            ones[i].isInCrew = false;
            if (ones[i].job <= guards) setJob(ones[i], ones[i].job);
        }
    }
    copyCame(n);
    if (copiesWanted && !coming.number && n.ms > copyAt) {
        copyAt = n.ms + 400, copiesWanted--;
        if (n.car || n.isDead || !copy(n.player, -1, guards, gunFor(), guardSafe)) copiesWanted = 0;
    }
    for (int i = 0; i < count; i++) {
        One& o = ones[i];
        if (!exists(o.who)) {
            forget(i--);
            continue;
        }
        const bool isDown = native<bool>(Fact::IsDead, o.who, true);
        if (isDown && !o.isDown) leaveCrew(o), o.target = {}, o.act = 0, say(nameOf(o), "is down");
        o.isDown = isDown;
        if (o.wantsClothes && dressSomebody(o.who, o.model, o.clothesBy, o.outfit)) o.wantsClothes = false;
    }
    if (n.ms < shownUntil && count)
        each([](One& o) { native(Fact::LightNow, placeOf(o.who) + Vec{0, 0, 1.3f}, 255, 150, 40, 3.0f, 9.0f); });
    if (!count) return;
    giveWeapons(n);
    startActs();
    if (n.ms > lookAt) lookAt = n.ms + 300, fight(n);
    goAlong(n);
}

void guardCame(Handle h, int);
bool stop() {
    copiesWanted = 0;
    maker::cancel(guardCame), cancelComing();
    while (huntedCount) spare(huntedCount - 1);
    if (coming.number && powers::isPlaying()) copyCame(powers::now());
    if (count) drop(count - 1);
    return count == 0 && !coming.number;
}

void guardCame(Handle h, int) {
    if (!h) return; // the maker has told why
    One* const o = add(h, people.find(thingOf(h).model()), guards);
    if (!o) return;
    setSafe(*o, guardSafe);
    want(*o, gunFor());
    say("Bodyguards", count, " with you");
}

}

const Power crewPower = {"Friends", [] { return count > 0 || copiesWanted > 0 || coming.number; }, frame, stop};

void cast::welcome(Handle h, int job) {
    if (add(h, people.find(thingOf(h).model()), job)) say("Your people", count, count == 1 ? " is here" : " are here");
}
bool cast::isPolice(Thing t) {
    static int group = -1;
    for (int i = 0; group < 0 && i < people.groupCount; i++) {
        const char* const g = tables::pool + people.groups[i];
        if (g[0] == 'P' && g[1] == 'o' && g[2] == 'l') group = i;
    }
    const int row = people.find(t.model());
    return row >= 0 && people.rows[row].group == group;
}
void cast::enlist(Handle h, uint32_t weapon, bool withConvoy) {
    One* const o = add(h, people.find(thingOf(h).model()), guards);
    if (o) want(*o, weapon), o->isWithConvoy = withConvoy;
}
bool cast::endEnlisted() {
    const int before = count;
    for (int i = count - 1; i >= 0; i--)
        if (ones[i].isWithConvoy) drop(i);
    return count < before;
}
void cast::clothesFound(Handle h, int row) {
    if (const int i = indexOf(h); i >= 0) ones[i].outfit = row;
}
void cast::sendAway() {
    maker::cancel(guardCame), cancelComing();
    say("Your people", count ? "good bye" : "nobody is here");
    copiesWanted = 0;
    while (count) drop(count - 1);
}

void cast::cloneMe() {
    const Now& n = powers::now();
    if (n.car) return say("Copy", "get out of the vehicle first");
    if (copy(n.player, -1, guards, inHand(n.player), false)) say("Copy", "another you, as a bodyguard");
}
void cast::copyThem() {
    if (!hasAny()) return;
    if (!isAlone() && count > 1) return say("Copy", "choose one of them first");
    const One from = first();
    if (from.isDown || native<Handle>(Fact::CarOf, from.who, false)) return say("Copy", "they have to stand");
    if (copy(from.who, from.row, from.job, from.weapon, from.isSafe)) say(nameOf(from), "there are two now");
}
void cast::callGuards() {
    forgetLost();
    if (guardLook == size(lookKeys)) {
        if (powers::now().car) return say("Bodyguards", "get out of the vehicle first");
        copiesWanted = guardCount;
        return say("Bodyguards", "coming");
    }
    const Now& n = powers::now();
    for (int i = 0; i < guardCount; i++) {
        Vec to = n.place - ahead(n.heading) * (3.5f + static_cast<float>(i / 3) * 1.5f) + beside(n.heading) * ((static_cast<float>(i % 3) - 1) * 1.6f);
        float ground;
        to.z = surfaceBelow(to + Vec{0, 0, 2}, ground) ? ground : n.place.z - 1;
        if (!maker::add({.kind = Kind::Person, .model = lookKeys[guardLook], .place = to, .heading = n.heading, .done = guardCame})) return say("Bodyguards", maker::lastProblem());
    }
    say("Bodyguards", "coming");
}

// ---------------------------------------------------------------- the rows
void cast::spinWho(int, int by) {
    if (hasAny()) chosen = (chosen + by + count + 1) % (count + 1);
}
void cast::tellWho(int, Text& out) {
    if (!count) return void(out << "nobody yet");
    if (!isAlone()) return void(out << "Everybody, " << count);
    out << nameOf(first()) << ", " << chosen << " of " << count;
}
void cast::chooseLooked() {
    const Now& n = powers::now();
    const Handle h = lookedAt(n, Kind::Person);
    if (!h) return say("Your people", "look at somebody");
    if (const int i = indexOf(h); i >= 0) return chosen = i + 1, shownUntil = n.ms + 6000, say(nameOf(ones[i]), "chosen");
    if (native<bool>(Fact::IsDead, h, true)) return say("Your people", "too late for that one");
    if (count == mostOnes) return say("Your people", "no room for more");
    if (native<Handle>(Fact::CarOf, h, false)) native(Fact::CarLeave, h, 0, 0);
    One* const o = add(h, people.find(thingOf(h).model()), follows);
    if (!o) return;
    o->isFromStreet = true, chosen = count, shownUntil = n.ms + 6000;
    say(o->row < 0 ? "Somebody" : nameOf(*o), "is with you now");
}

void cast::spinJob(int, int by) {
    if (!hasAny()) return;
    const int job = (first().job + by + jobCount) % jobCount;
    each([&](One& o) { setJob(o, job); });
}
void cast::tellJob(int, Text& out) { count ? out << jobNames[first().job] : out << "-"; }
void cast::spinSafe(int, int) {
    if (!hasAny()) return;
    const bool on = !first().isSafe;
    each([&](One& o) { setSafe(o, on); });
}
void cast::tellSafe(int, Text& out) { out << (!count ? "-" : first().isSafe ? "On" : "Off"); }
void cast::spinAct(int, int by) {
    if (!hasAny()) return;
    constexpr int known_ = chosenAct;
    const int act = (first().act + by + known_) % known_;
    each([&](One& o) {
        if (!o.isHuman || o.isDown) return;
        stopTasks(o);
        o.act = act, o.wantsAct = act > 0, o.target = {};
        if (!act && o.job >= stays) setJob(o, o.job);
    });
}
void cast::actThem(int row) {
    if (!hasAny()) return;
    each([&](One& o) {
        if (!o.isHuman || o.isDown) return;
        stopTasks(o);
        o.act = chosenAct, o.clip = static_cast<uint32_t>(moves.rows[row].key), o.wantsAct = true, o.target = {};
    });
    sayTo(moves.name(row));
}
bool cast::isOurs(Handle h) { return indexOf(h) >= 0; }
void cast::tellAct(int, Text& out) { out << (count ? actNames[first().act] : "-"); }
void cast::spinClothes(int, int by) {
    if (hasAny()) each([&](One& o) { o.wantsClothes = !o.isDown, o.clothesBy = by; });
}
void cast::tellClothes(int, Text& out) { out << (!count ? "-" : first().wantsClothes ? "looking" : "change"); }

void cast::arm(int row) {
    if (!hasAny()) return;
    each([&](One& o) { want(o, static_cast<uint32_t>(weapons.rows[row].key)); });
    sayTo(weapons.name(row));
}
void cast::armLikeMe() {
    if (!hasAny()) return;
    const uint32_t weapon = inHand(powers::now().player);
    if (!weapon) return say("Weapon", "take one in your hand first");
    each([&](One& o) { want(o, weapon); });
    const int row = weapons.find(weapon);
    sayTo(row < 0 ? "the same as you" : weapons.name(row));
}
void cast::disarm() {
    if (!hasAny()) return;
    each([](One& o) { o.weapon = 0, o.wantsWeapon = false, player::equip(o.who, bareHands); });
    sayTo("hands free");
}
void cast::comeHere() {
    if (!hasAny()) return;
    const Now& n = powers::now();
    int i = 0;
    each([&](One& o) {
        if (native<Handle>(Fact::CarOf, o.who, false)) return;
        setPlace(o.who, n.place + ahead(n.heading) * (2.5f + static_cast<float>(i / 4) * 1.3f) + beside(n.heading) * ((static_cast<float>(i % 4) - 1.5f) * 1.2f) + Vec{0, 0, 0.2f});
        o.ordered = {}, i++;
    });
    sayTo("here");
}
void cast::getUp() {
    if (!hasAny()) return;
    each([](One& o) {
        if (o.isDown) native(Fact::Resurrect, o.who), native(Fact::Revive, o.who);
        const int full = native<int>(Fact::MostHealth, o.who);
        if (full > 0) native(Fact::SetHealth, o.who, full, Handle(), 0, 0);
        if (!o.isDown) return;
        o.isDown = false, setJob(o, o.job);
        if (o.weapon) o.wantsWeapon = true;
    });
    sayTo("like new");
}
void cast::attackLooked() {
    if (!hasAny()) return;
    const Now& n = powers::now();
    const Handle h = lookedAt(n, Kind::Person);
    if (!h) return say("Attack", "look at somebody");
    int sent = 0;
    each([&](One& o) {
        if (o.who != h && !o.isDown) attack(o, h), sent++;
    });
    if (sent) hunt(h);
    say("Attack", sent, sent == 1 ? " goes" : " go");
}
void cast::standDown() {
    if (!hasAny()) return;
    each([](One& o) {
        if (!o.target) return;
        setJob(o, o.job);
    });
    sayTo("stop");
}
void cast::intoCar() {
    const Now& n = powers::now();
    if (!hasAny()) return;
    if (!n.car) return say("Into my vehicle", "sit in one first");
    each([&](One& o) { intoSeat(n, o, true); });
    sayTo("gets in, as far as there are seats");
}
void cast::outOfCar() {
    if (!hasAny()) return;
    each([](One& o) {
        if (native<Handle>(Fact::CarOf, o.who, false)) native(Fact::CarLeave, o.who, 0, 0);
    });
    sayTo("gets out");
}
void cast::letGo() {
    if (!hasAny()) return;
    sayTo("free to go");
    if (isAlone()) return release(chosen - 1);
    while (count) release(count - 1);
}
void cast::takeAway() {
    if (!hasAny()) return;
    sayTo("gone");
    if (isAlone()) return drop(chosen - 1);
    while (count) drop(count - 1);
}

constexpr Catalog cast::armoury = {"A weapon for them", tables::weaponRows, size(tables::weaponRows), tables::weaponGroups, size(tables::weaponGroups), tables::weaponMakes, 0,
                                   Icon::Gun, 1, "Give it", cast::arm};
constexpr Catalog cast::theirMoves = {"What they do", tables::moveRows, size(tables::moveRows), tables::moveGroups, size(tables::moveGroups), tables::moveMakes, 0,
                                      Icon::Play, 5, "Do it", cast::actThem};

}
