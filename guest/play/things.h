// Everything that stands and moves in the world. A Thing is the game's own object: good for this frame only.
#pragma once
#include "native.h"

namespace chancla {

enum class Kind : uint8_t { Car = 2, Person = 3, Object = 4 };

class Thing {
public:
    constexpr explicit Thing(uint64_t place = 0) : at_(place) {}
    explicit operator bool() const { return at_ != 0; }
    bool operator==(const Thing&) const = default;

    uint64_t address() const { return at_; }
    Kind kind() const { return static_cast<Kind>(at<uint8_t>(at_ + 0x30)); }
    uint32_t id() const { return at<uint32_t>(at_ + 0x9c); }
    uint64_t model() const { return at<uint64_t>(shape() + 0x60); }
    Vec right() const { return vec(0x40); }
    Vec forward() const { return vec(0x50); }
    Vec up() const { return vec(0x60); }
    Vec place() const;
    Vec low() const { return corner(0x30); } // of its box, in its own axes
    Vec high() const { return corner(0x40); }
    bool isStreet() const { const uint32_t o = origin(); return o >= 1 && o <= 5; } // not of a mission, nor of a script
    bool isHuman() const { return at<uint32_t>(shape() + 0x264) == 0xf6a70676; }
    bool isOut() const { return (at<uint32_t>(at_ + 0xe8) & 4) != 0; } // a person that is really in the world
    uint8_t carType() const { return at<uint8_t>(at_ + 0xfa); }        // 0 car, 7 motorcycle, 9 boat
    Vec world(const Vec& own) const { return place() + right() * own.x + forward() * own.y + up() * own.z; }

private:
    uint64_t shape() const { return at<uint64_t>(at_ + 0x20); }
    uint32_t origin() const { return at<uint32_t>(at_ + 0xe8) >> 18 & 15; }
    Vec vec(uint64_t place) const { return {at<float>(at_ + place), at<float>(at_ + place + 4), at<float>(at_ + place + 8)}; }
    Vec corner(uint64_t place) const { return {at<float>(shape() + place), at<float>(shape() + place + 4), at<float>(shape() + place + 8)}; }

    uint64_t at_;
};

// Those that were looked at and are of no use, for a while: the dead, or drivers. So that a search for the nearest few goes on
// to the ones behind them.
class PassedOver {
public:
    void add(uint32_t id, uint64_t ms) { one_[next_] = {id, ms + 4000}, next_ = (next_ + 1) % size(one_); }
    bool has(uint32_t id, uint64_t ms) const {
        for (const One& o : one_)
            if (o.id == id && ms < o.until) return true;
        return false;
    }

private:
    struct One { uint32_t id; uint64_t until; };
    One one_[64] = {};
    int next_ = 0;
};

Thing thingOf(Handle handle);
// `make`: also when the game has no handle for it yet. There are few of them, so only for things that are acted on.
Handle handleOf(Thing thing, bool make = true);

// One list of the game. Its places are not all in use.
class Things {
public:
    explicit Things(Kind kind);
    int slots() const { return slots_; }
    Thing operator[](int slot) const; // nothing when it is not in use
    Thing byId(uint32_t id) const;
    int used() const;

private:
    uint64_t items_ = 0, flags_ = 0;
    uint32_t step_ = 0;
    int slots_ = 0;
};

// The nearest ones around a place, nearest first.
struct Near {
    Thing thing;
    Vec place;
    float distance;
};
template <class Wanted> int nearest(Kind kind, const Vec& middle, float radius, Near* out, int most, Wanted wanted) {
    const Things all(kind);
    int n = 0;
    for (int i = 0; i < all.slots(); i++) {
        const Thing t = all[i];
        if (!t) continue;
        const Vec place = t.place();
        const float d = (place - middle).size();
        if (d > radius || (n == most && d >= out[n - 1].distance) || !wanted(t)) continue;
        int k = n < most ? n++ : n - 1;
        for (; k > 0 && out[k - 1].distance > d; k--) out[k] = out[k - 1];
        out[k] = {t, place, d};
    }
    return n;
}

bool exists(Handle h);
inline Vec placeOf(Handle h) { return native<Vec>(Fact::Place, h, true); }
inline Vec velocityOf(Handle h) { return native<Vec>(Fact::Velocity, h, false); }
void setVelocity(Handle h, const Vec& v); // never faster than anything in the game can be
inline void setPlace(Handle h, const Vec& v) { native(Fact::SetPlace, h, v, true, false, false, 0.0f); }
void hold(Handle h, bool on); // in its place, or free again. Nothing when it is gone
bool isHeld(Handle h); // by anybody of us
void knockOver(Handle person); // so that a speed moves them. Harms nobody
bool isPerson(Handle h);
Handle rideOf(Handle person); // what they sit in. Nothing for all others
// Somebody who is carried: they hang limp all the way, as on their feet they would not care for a speed.
class Carried {
public:
    void limp(Handle person, uint64_t ms);
    void keep(Handle person, const Vec& to, uint64_t ms); // and helped along when they stay behind
    static void end(Handle person); // they get up when they lie still
private:
    uint64_t next_ = 0, farSince_ = 0;
    float from_ = 0;
    int tries_ = 0;
};
// Everything that something pulls at, for as long as it does.
template <int most> class Floating {
public:
    // In each frame in which it is pulled at. Nobody gets up meanwhile, and what slept is awake. true: it is new
    bool hold(Handle h, bool isSomebody, uint64_t ms) {
        int i = 0;
        while (i < count_ && one_[i].who != h) i++;
        const bool isNew = i == count_;
        if (isNew) {
            if (count_ == most) letGo(i = 0);
            one_[i = count_++] = {h, isSomebody, ms, {}};
            native(Fact::Wake, h);
        }
        one_[i].seenAt = ms;
        if (isSomebody) one_[i].carried.limp(h, ms);
        return isNew;
    }
    // Whoever is no longer pulled at may get up again.
    void sweep(uint64_t ms) {
        for (int i = 0; i < count_; i++)
            if (ms - one_[i].seenAt > 500) letGo(i--);
    }
    template <class Each> void end(Each each) {
        while (count_) {
            const Handle h = one_[0].who;
            letGo(0);
            if (exists(h)) each(h);
        }
    }
    void end() { end([](Handle) {}); }
    bool isEmpty() const { return !count_; }

private:
    void letGo(int i) {
        if (one_[i].isSomebody) Carried::end(one_[i].who);
        one_[i] = one_[--count_];
    }
    struct One {
        Handle who;
        bool isSomebody;
        uint64_t seenAt;
        Carried carried;
    };
    One one_[most] = {};
    int count_ = 0;
};
inline void keep(Handle h) { native(Fact::KeepEntity, h, true, true); }
// Turning something sets its speed to 0, so this gives it back.
void turn(Handle h, const Vec& angles, const Vec& velocity);
// Of things that we made, or of the street. The vehicle that the player sits in goes once the player is out.
void remove(Handle h);
void removeWaiting();
bool surfaceBelow(const Vec& from, float& height); // ground or water. false: nothing there, or not loaded
// What a straight line meets. flags: 1 the world, 0x13 also vehicles and things, 0x1f also people.
bool lineHits(const Vec& from, const Vec& to, int flags, Handle ignore, Vec& where, Handle* what = nullptr, Vec* normal = nullptr); // normal: straight out of what was hit
bool waterAt(const Vec& place, float& height);

}
