// What happens to everybody around the player: zombies, a riot, a black hole, no gravity, animals from the sky.
#include "aim.h"
#include "cast.h"
#include "make.h"
#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

int world::zombies, world::riot, world::hole, world::floating, world::animalRain;
constexpr const char* const world::holeNames[] = {"Off", "Black hole", "Magnet"};

namespace {

using namespace world;

constexpr uint32_t bareHands = 0xa2719263;

// ---------------------------------------------------------------- the people of the street, turned into something else
class Mob {
public:
    void frame(const Now& n) {
        const int mode = zombies ? 1 : riot ? 2 : 0;
        if (mode != mode_) {
            if (count_) return void(release(count_ - 1)); // first the old ones, one in each frame
            mode_ = mode;
            if (mode_) begin();
        }
        if (!mode_) return;
        if (n.ms >= next_) next_ = n.ms + 120, turnSome(n);
        look(n);
        if (n.ms - since_ > 12000 && !isTold_) isTold_ = true, tell();
        if (mode_ == 1) {
            for (int i = 0; i < count_; i++)
                if (!ones_[i].isDead && exists(ones_[i].who)) native(Fact::MoveRate, ones_[i].who, ones_[i].pace);
            showScore("Zombies", static_cast<float>(count_ - dead()), "");
            if (killed_) showScore("Down", static_cast<float>(killed_), "");
        }
    }
    bool end() {
        for (int left = 4; count_ && left > 0; left--) release(count_ - 1);
        if (count_) return false; // what they are is still needed to let the others go
        mode_ = 0, killed_ = 0;
        return true;
    }
    bool isOn() const { return mode_ != 0 || count_ > 0; }

private:
    struct One {
        Handle who, target;
        uint32_t id, side, gun;
        uint64_t toldAt, outAt, actAt;
        float pace;
        bool isDead, isSimple; // the game's own way to fight did not start, so ours does it
    };
    static constexpr float reach = 55;

    void begin() {
        since_ = nowMs(), isTold_ = false, fought_ = simple_ = 0;
        const uint32_t me = native<uint32_t>(Fact::Side, powers::now().player);
        const uint32_t riot[] = {cast::sideOf(cast::riotA), cast::sideOf(cast::riotB), cast::sideOf(cast::riotC)}, zombie = cast::sideOf(cast::dead);
        if (mode_ == 1) return cast::hate(zombie, me);
        for (const uint32_t a : riot)
            for (const uint32_t b : riot) cast::hate(a, b);
    }
    void tell() const {
        const char* const name = mode_ == 1 ? "zombies" : "riot";
        report(name, ": people in it ", count_), report(name, ": fight by the game ", fought_), report(name, ": fight our way ", simple_);
    }
    int dead() const {
        int n = 0;
        for (int i = 0; i < count_; i++) n += ones_[i].isDead;
        return n;
    }
    bool isIn(uint32_t id) const {
        for (int i = 0; i < count_; i++)
            if (ones_[i].id == id) return true;
        return false;
    }
    void turnSome(const Now& n) {
        if (count_ == size(ones_)) return;
        static Near near[3];
        const int found = nearest(Kind::Person, n.place, reach, near, size(near), [&](Thing t) { return t != n.body && t.isStreet() && t.isOut() && t.isHuman() && !isIn(t.id()) && !dead_.has(t.id(), n.ms) && !(mode_ == 1 && cast::isPolice(t)); });
        for (int i = 0; i < found && count_ < size(ones_); i++) {
            const Handle h = handleOf(near[i].thing);
            if (!h || cast::isOurs(h) || native<bool>(Fact::IsDead, h, true)) {
                dead_.add(near[i].thing.id(), n.ms);
                continue;
            }
            One o = {};
            o.who = h, o.id = near[i].thing.id(), o.side = native<uint32_t>(Fact::Side, h), o.gun = bareHands, o.pace = 0.55f + chance() * 0.7f;
            native(Fact::TasksStop, h, 0, 0, 1, 1, 0);
            native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true), cast::makeFearless(h);
            native(Fact::SideSet, h, cast::sideOf(mode_ == 1 ? cast::dead : static_cast<cast::Camp>(cast::riotA + count_ % 3)), 0);
            if (mode_ == 1) player::equip(h, bareHands), native(Fact::Drunk, h, true, 1.0f);
            else {
                static constexpr uint32_t guns[] = {0x362c337e, 0x78f78bad, 0xf238661c, bareHands};
                o.gun = guns[static_cast<int>(chance() * 3.99f)];
                if (o.gun != bareHands) player::armSoon(h, o.gun);
            }
            ones_[count_++] = o;
        }
    }
    // A few in each turn get something to do.
    void look(const Now& n) {
        for (int k = 0; k < 2 && count_; k++) {
            turn_ = (turn_ + 1) % count_;
            One& o = ones_[turn_];
            if (!exists(o.who) || (placeOf(o.who) - n.place).size() > reach * 1.8f) {
                release(turn_);
                continue;
            }
            const bool isDead = native<bool>(Fact::IsDead, o.who, true);
            if (isDead && !o.isDead) killed_++;
            o.isDead = isDead;
            if (isDead) continue;
            // First out of the vehicle. An order to fight before that would bring them back in.
            if (native<Handle>(Fact::CarOf, o.who, false)) {
                if (n.ms - o.outAt > 4000) o.outAt = n.ms, native(Fact::CarLeave, o.who, 0, 0);
                continue;
            }
            if (o.outAt && n.ms - o.outAt < 1200) continue; // still at the door
            const bool hasTarget = o.target && exists(o.target) && !native<bool>(Fact::IsDead, o.target, true);
            if (hasTarget && o.isSimple) {
                if (n.ms - o.toldAt < 15000) act(n, o);
                else o.target = {};
                continue;
            }
            if (hasTarget) {
                if (native<bool>(Fact::InCombat, o.who, o.target)) {
                    if (!o.actAt) o.actAt = n.ms, fought_++;
                    if (n.ms - o.toldAt < 12000) continue;
                } else if (n.ms - o.toldAt > 2500) {
                    o.isSimple = true, o.toldAt = n.ms, o.actAt = 0, simple_++;
                    native(Fact::TasksStop, o.who, 0, 0, 1, 1, 0);
                    continue;
                } else {
                    continue;
                }
            }
            o.target = pickTarget(n, o), o.toldAt = n.ms, o.actAt = 0;
            constexpr int alsoUnarmed = 16;
            if (o.target && !o.isSimple) native(Fact::Attack, o.who, o.target, 0, alsoUnarmed, 0, 0);
        }
    }
    // Without the game's help: walk up to them and hit, or shoot from where one stands.
    void act(const Now& n, One& o) {
        if (n.ms < o.actAt) return;
        const Vec at = placeOf(o.who), to = placeOf(o.target);
        const float far = (to - at).size();
        o.actAt = n.ms + 900 + static_cast<uint64_t>(chance() * 500);
        const bool isMe = o.target == n.player;
        if (o.gun != bareHands && far > 3 && far < 40) {
            Vec hit;
            const Vec way = (to - at).unit(), from = at + Vec{0, 0, 0.5f} + way * 0.9f, end = to + Vec{chance() - 0.5f, chance() - 0.5f, 0.2f};
            native(Fact::SetHeading, o.who, headingOf(way));
            if (!lineHits(from, end, 1, o.who, hit)) return native(Fact::Bullet, from, end, isMe ? 8 : 25, true, o.gun, o.who, false, -1.0f, false);
        }
        if (far > 1.9f) return native(Fact::GoToThing, o.who, o.target, -1, mode_ == 1 && far > 25 ? 3.0f : 2.0f, 0.5f);
        native(Fact::SetHeading, o.who, headingOf(to - at));
        if (!isMe || !player::godMode) native(Fact::Hurt, o.target, isMe ? 7 : 20, 0, o.who, false, bareHands);
    }
    Handle pickTarget(const Now& n, const One& o) {
        // Zombies like the player best. In a riot everybody is against everybody, and the player may watch.
        if (mode_ == 1 && !n.isDead && !player::ignoredByAll && chance() < 0.75f) return n.player;
        const Vec at = placeOf(o.who);
        static Near near[5];
        const int found = nearest(Kind::Person, at, 35, near, size(near), [&](Thing t) { return t != n.body && t.isOut() && t.id() != o.id && !(mode_ == 1 && isIn(t.id())); });
        if (!found) return mode_ == 1 && !n.isDead ? n.player : Handle{};
        const Handle h = handleOf(near[static_cast<int>(chance() * (static_cast<float>(found) - 0.01f))].thing);
        return h && !native<bool>(Fact::IsDead, h, true) ? h : Handle{};
    }
    void release(int i) {
        const One o = ones_[i];
        ones_[i] = ones_[--count_];
        if (!exists(o.who)) return;
        native(Fact::CalmPerson, o.who, false), native(Fact::KeepTask, o.who, false);
        if (mode_ == 1) native(Fact::Drunk, o.who, false, 0.0f), native(Fact::MoveRate, o.who, 1.0f);
        if (native<bool>(Fact::IsDead, o.who, true)) return;
        constexpr int usesVehicles = 1, alwaysFights = 5, all = 0x7ff;
        native(Fact::CombatAttribute, o.who, usesVehicles, true), native(Fact::CombatAttribute, o.who, alwaysFights, false), native(Fact::FleeRules, o.who, all, false);
        if (o.side) native(Fact::SideSet, o.who, o.side, 0);
        if (o.gun != bareHands) player::equip(o.who, bareHands);
        native(Fact::TasksStop, o.who, 0, 0, 1, 1, 0), native(Fact::Wander, o.who, -1000.0f, 0);
    }

    One ones_[36] = {};
    PassedOver dead_ = {};
    int count_ = 0, mode_ = 0, turn_ = 0, killed_ = 0, fought_ = 0, simple_ = 0;
    uint64_t next_ = 0, since_ = 0;
    bool isTold_ = false;
};
constinit Mob mob = {};

// ---------------------------------------------------------------- a place that pulls at everything
class Hole {
public:
    void frame(const Now& n) {
        if (!hole) return end();
        if (mode_ != hole) end(), mode_ = hole, at_ = n.place + ahead(n.heading) * 32 + Vec{0, 0, 13};
        const Vec middle = mode_ == 1 ? at_ : n.moverThing().place() + Vec{0, 0, 1};
        if (mode_ == 1) {
            if ((at_ - n.place).size() > 160) at_ = n.place + ahead(n.heading) * 32 + Vec{0, 0, 13}; // it comes along
            native(Fact::LightNow, middle, 130, 40, 255, 34.0f, 22.0f);
        }
        const float rest = mode_ == 1 ? 3.5f : 4.5f, reach = mode_ == 1 ? 65 : 45;
        static Near near[16];
        static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
        int held = 0;
        for (const Kind kind : kinds) {
            const int found = nearest(kind, middle, reach, near, kind == Kind::Car ? 14 : 10, [&](Thing t) { return t != n.carThing && t != n.body && (kind == Kind::Car || t.isOut()); });
            for (int i = 0; i < found; i++) {
                const Handle h = handleOf(near[i].thing);
                if (!h || cast::isOurs(h)) continue;
                if (isNew(h)) {
                    if (kind == Kind::Person) knockOver(h);
                    native(Fact::Wake, h);
                }
                const Vec d = middle - near[i].place, in = d.unit(), round = Vec{-in.y, in.x, 0.15f};
                const float far = d.size(), pull = far < rest ? -3 : clamp(7 + (reach - far) * 0.35f, 7, 26);
                setVelocity(h, in * pull + round * (mode_ == 1 ? 9.0f : 3.0f) + (mode_ == 2 ? n.velocity : Vec{}));
                native(Fact::SetSpin, h, Vec{1.2f, 0.8f, 1.5f});
                held += far < rest * 3;
            }
        }
        if (held) showScore(mode_ == 1 ? "Black hole" : "Magnet", static_cast<float>(held), "");
    }
    // It gives everything back at once.
    void end() {
        if (!mode_) return;
        for (int i = 0; i < size(known_); i++) {
            const Handle h = known_[i];
            known_[i] = {};
            if (!exists(h)) continue;
            const Vec away = (placeOf(h) - at_).unit();
            if (mode_ == 1) setVelocity(h, away * 26 + Vec{0, 0, 6});
        }
        mode_ = 0, next_ = 0;
    }
    bool isOn() const { return mode_ != 0; }

private:
    bool isNew(Handle h) {
        for (const Handle& k : known_)
            if (k == h) return false;
        known_[next_] = h, next_ = (next_ + 1) % size(known_);
        return true;
    }
    int mode_ = 0, next_ = 0;
    Vec at_;
    Handle known_[40] = {};
};
constinit Hole pulls = {};

// ---------------------------------------------------------------- no weight
Handle light[40];
int lightNext;
void drift(const Now& n) {
    static Near near[14];
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    for (const Kind kind : kinds) {
        const int found = nearest(kind, n.place, 60, near, size(near), [&](Thing t) { return t != n.carThing && t != n.body && (kind == Kind::Car || t.isOut()); });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(near[i].thing);
            if (!h || cast::isOurs(h)) continue;
            bool isNew = true;
            for (const Handle& l : light) isNew = isNew && l != h;
            if (isNew) {
                if (kind == Kind::Person) knockOver(h);
                native(Fact::Wake, h);
                light[lightNext] = h, lightNext = (lightNext + 1) % size(light);
                native(Fact::SetSpin, h, Vec{chance() - 0.5f, chance() - 0.5f, chance() - 0.5f});
            }
            const Vec v = velocityOf(h);
            const float height = native<float>(Fact::HeightAbove, h, false), rise = height < 5 ? 1.3f : height > 9 ? -0.5f : 0.2f;
            setVelocity(h, {v.x * 0.995f, v.y * 0.995f, mix(v.z, rise, 0.08f) + gravity * n.gameSeconds});
        }
    }
}

// ---------------------------------------------------------------- animals from the sky
constexpr uint64_t beasts[] = {0xf214beddcca5d317, 0xe7f7f58dc54686d9, 0xf54fe917bd4c3602, 0xe69175f200b551c1, 0xb63445f9ac41bf1a, 0xba88840521297b20, 0x3cd15bc7ae86f886, 0xc6e7e49266b1ee9f};
constinit Made<16> beastsHere = {};
uint64_t beastAt;
void fell(Handle h, int) {
    if (!h) return void(animalRain = 0);
    if (!animalRain) return remove(h);
    if (beastsHere.count == size(beastsHere.list)) beastsHere.drop(0);
    keep(h), beastsHere.add(h);
    native(Fact::SetInvincible, h, true);
    const Now& n = powers::now();
    setPlace(h, n.place + Vec{chance() * 44 - 22, chance() * 44 - 22, 32});
    knockOver(h), setVelocity(h, {0, 0, -8});
    native(Fact::Wander, h, -1000.0f, 0);
}

// ---------------------------------------------------------------- once for everything around
enum Sweep { none, burns, blows, goes };
int sweep;
uint64_t sweepUntil, sweepAt;
Handle done[60];
int doneCount, sweptCount;

void begin(int what, const char* name, const char* text) {
    sweep = what, sweepUntil = nowMs() + 6000, sweepAt = 0, doneCount = sweptCount = 0;
    say(name, text);
}
void sweepSome(const Now& n) {
    if (n.ms < sweepAt) return;
    sweepAt = n.ms + (sweep == blows ? 90 : 30);
    static Near near[size(done) + 1];
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    for (const Kind kind : kinds) {
        if (sweep == blows && kind == Kind::Person) break;
        const int found = nearest(kind, n.place, 65, near, size(near), [&](Thing t) { return t != n.carThing && t != n.body && t.isStreet() && (kind == Kind::Car || t.isOut()); });
        int acts = 0;
        for (int i = 0; i < found && acts < 2; i++) {
            const Handle h = handleOf(near[i].thing);
            bool isNew = h && !cast::isOurs(h);
            for (int k = 0; k < doneCount; k++) isNew = isNew && done[k] != h;
            if (!isNew) continue;
            if (doneCount == size(done)) return void(sweep = none);
            acts++, sweptCount++;
            if (sweep == burns) native(Fact::Burn, h, 1.0f, 0, 0);
            if (sweep == blows) native(Fact::CarExplode, h, true, false, Handle{});
            if (sweep == goes) keep(h), remove(h);
            else done[doneCount++] = h;
        }
        if (acts) return;
    }
    if (n.ms > sweepUntil || sweep != goes) sweep = none;
}

bool isOn() { return zombies || riot || mob.isOn() || hole || pulls.isOn() || floating || animalRain || beastsHere.count || sweep; }

void frame(const Now& n) {
    if (zombies || riot || mob.isOn()) mob.frame(n);
    if (hole || pulls.isOn()) pulls.frame(n);
    if (floating) drift(n);
    if (animalRain && n.ms > beastAt && maker::waiting() == 0) {
        beastAt = n.ms + 900;
        maker::add({.kind = Kind::Person, .model = beasts[static_cast<int>(chance() * (size(beasts) - 0.01f))], .place = n.place + Vec{0, 0, 30}, .heading = chance() * 6, .done = fell});
    }
    if (!animalRain && beastsHere.count) beastsHere.clear(2);
    if (sweep) sweepSome(n);
}

bool stop() {
    zombies = riot = hole = floating = animalRain = 0, sweep = none;
    maker::cancel(fell);
    pulls.end();
    const bool isDone = beastsHere.clear();
    return mob.end() && isDone;
}

}

const Power chaosPower = {"Chaos", isOn, frame, stop};

void world::burnAll() { begin(burns, "Fire", "everywhere"); }
void world::blowAll() { begin(blows, "Explosions", "every vehicle around you"); }
void world::sweepAll() { begin(goes, "Everybody", "gone"); }
void world::stopFires() {
    const Now& n = powers::now();
    native(Fact::FireStop, n.place, 80.0f);
    say("Fires", "out");
}

}
