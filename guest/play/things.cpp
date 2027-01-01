#include "things.h"
#include "parts.h"

namespace chancla {

Vec Thing::place() const {
    constexpr float cell = 32;
    return {at<float>(at_ + 0x70) + cell * at<int16_t>(at_ + 0x7c), at<float>(at_ + 0x74) + cell * at<int16_t>(at_ + 0x7e), at<float>(at_ + 0x78)};
}

Thing thingOf(Handle handle) {
    if (!handle) return Thing();
    alignas(16) const Handle copy = handle;
    return Thing(routine<uint64_t(const Handle*)>(Fact::HandleThing)(&copy));
}

static bool hasRoomForHandles() {
    constexpr uint32_t reserve = 512; // for the game itself
    static constexpr Fact tables[] = {Fact::HandlesA, Fact::HandlesB};
    for (const Fact table : tables) {
        const uint64_t t = game<uint64_t>(table);
        if (isPointer(t) && at<uint32_t>(t + 0x10) + reserve > at<uint32_t>(t + 0xc)) return false;
    }
    return true;
}

Handle handleOf(Thing thing, bool make) {
    alignas(16) Handle handle;
    if (thing) routine<void(uint64_t, Handle*, int)>(Fact::ThingHandle)(thing.address(), &handle, make && hasRoomForHandles() ? 2 : 0);
    return handle;
}

Things::Things(Kind kind) {
    const uint64_t list = known(Fact::Things) ? at<uint64_t>(live(Fact::Things) + 8 * static_cast<uint64_t>(kind)) : 0;
    if (!isPointer(list)) return;
    items_ = at<uint64_t>(list), flags_ = at<uint64_t>(list + 0x20), step_ = at<uint32_t>(list + 8);
    const uint32_t slots = at<uint32_t>(list + 0xc);
    slots_ = isPointer(items_) && isPointer(flags_) && step_ >= 0x100 && slots <= 32768 ? static_cast<int>(slots) : 0;
}

Thing Things::operator[](int slot) const {
    constexpr uint32_t inUse = 0x1ffff;
    if (slot < 0 || slot >= slots_ || (at<uint32_t>(flags_ + 4 * static_cast<uint64_t>(slot)) & inUse) != inUse) return Thing();
    const uint64_t thing = items_ + static_cast<uint64_t>(slot) * step_;
    const bool isWhole = (at<uint8_t>(thing + 0x34) & 3) != 0 && isPointer(at<uint64_t>(thing + 0x20));
    return Thing(isWhole ? thing : 0);
}

Thing Things::byId(uint32_t id) const {
    const Thing t = (*this)[static_cast<int>(id & 0x1ffff)];
    return t && t.id() == id ? t : Thing();
}

int Things::used() const {
    int n = 0;
    for (int i = 0; i < slots_; i++) n += static_cast<bool>((*this)[i]);
    return n;
}

bool exists(Handle h) { return h && native<bool>(Fact::EntityExists, h); }

void turn(Handle h, const Vec& angles, const Vec& velocity) {
    native(Fact::SetRotation, h, angles, 2, true);
    setVelocity(h, velocity);
}

void setVelocity(Handle h, const Vec& v) {
    constexpr float fastest = 130;
    const float speed = v.size();
    if (speed != speed) return; // no number at all
    native(Fact::SetVelocity, h, speed > fastest ? v * (fastest / speed) : v);
}

// Who holds what. So that a toy that holds everything does not let go of what somebody else needs held.
static Handle held_[300];
static int heldNext;
bool isHeld(Handle h) {
    for (const Handle& o : held_)
        if (h && o == h) return true;
    return false;
}
void hold(Handle h, bool on) {
    if (on && h && !isHeld(h)) {
        for (int i = 0; i < size(held_) && held_[heldNext]; i++) heldNext = (heldNext + 1) % size(held_);
        held_[heldNext] = h, heldNext = (heldNext + 1) % size(held_);
    }
    if (!on)
        for (Handle& o : held_)
            if (o == h) o = {};
    if (!exists(h)) return;
    // The game notes which script holds a person, and nobody else can let them go.
    if (const Thing t = thingOf(h); !t || t.kind() != Kind::Person) return void(native(Fact::Freeze, h, on));
    const SameScript script;
    if (script.isGood()) native(Fact::Freeze, h, on);
}

void knockOver(Handle person) { native(Fact::Explode, placeOf(person) - Vec{0, 0, 0.5f}, 12, 0, 0.02f, false, true, 0.0f); }

bool isPerson(Handle h) {
    const Thing t = exists(h) ? thingOf(h) : Thing();
    return t && t.kind() == Kind::Person;
}

Handle rideOf(Handle person) { return isPerson(person) ? native<Handle>(Fact::CarOf, person, false) : Handle{}; }

static void goLimp(Handle person, int least, int most) {
    constexpr uint32_t relaxed = 0x4349e22b;
    if (!known(Fact::GoLimp)) return knockOver(person);
    alignas(16) static uint32_t how[32];
    how[0] = relaxed, how[1] = static_cast<uint32_t>(least), how[2] = static_cast<uint32_t>(most);
    native(Fact::MayFall, person, true);
    native<bool>(Fact::GoLimp, person, &how[0]);
}

void Carried::limp(Handle person, uint64_t ms) {
    if (ms < next_) return;
    const bool isDown = known(Fact::IsFalling) && native<bool>(Fact::IsFalling, person);
    if (isDown) tries_ = 0;
    else tries_++ & 1 ? knockOver(person) : goLimp(person, 10000, 60000);
    next_ = ms + (isDown ? 150 : 400);
}

void Carried::keep(Handle person, const Vec& to, uint64_t ms) {
    limp(person, ms);
    const Vec now = placeOf(person), d = to - now;
    if (d.size() < 2) farSince_ = 0;
    else if (!farSince_) farSince_ = ms, from_ = d.size();
    else if (ms - farSince_ > 700) { // does not come along: helped once
        farSince_ = 0;
        if (d.size() > from_ * 0.8f) setPlace(person, now + d * 0.5f), next_ = 0;
    }
}

void Carried::end(Handle person) {
    if (exists(person)) goLimp(person, 1500, 8000);
}

static Handle waiting_[8];

void removeWaiting() {
    for (Handle& h : waiting_)
        if (const Handle now = h) h = {}, remove(now);
}

void remove(Handle h) {
    const Thing t = exists(h) ? thingOf(h) : Thing();
    if (!t) return;
    hold(h, false); // should it have to stay
    const Handle me = native<Handle>(Fact::PlayerHandle);
    if (h == me) return;
    if (exists(me) && native<Handle>(Fact::CarOf, me, false) == h) {
        for (Handle& w : waiting_)
            if (!w || w == h) return void(w = h);
        return;
    }
    const Fact how = t.kind() == Kind::Car ? Fact::CarDelete : Fact::ThingDelete;
    if (known(how)) routine<void(uint64_t)>(how)(t.address());
}

bool surfaceBelow(const Vec& from, float& height) {
    alignas(16) static float z[4];
    z[0] = 0;
    const bool isThere = native<int>(Fact::Surface, from, 1, &z[0]) != 0 && z[0] > -200 && z[0] < 4000 && z[0] != 0;
    if (isThere) height = z[0];
    return isThere;
}

bool lineHits(const Vec& from, const Vec& to, int flags, Handle ignore, Vec& where, Handle* what, Vec* normal) {
    constexpr int ready = 2;
    alignas(16) static struct { int32_t hit[4]; Vec end, normal; Handle entity; } result;
    result = {};
    const int ray = native<int>(Fact::Ray, from, to, flags, ignore, 0);
    if (!ray || native<int>(Fact::RayResult, ray, &result.hit[0], &result.end, &result.normal, &result.entity, 0) != ready || !result.hit[0]) return false;
    where = result.end;
    if (what) *what = result.entity;
    if (normal) *normal = result.normal;
    return true;
}

bool waterAt(const Vec& place, float& height) {
    alignas(16) static float z[4];
    z[0] = 0;
    if (!native<bool>(Fact::WaterHeight, place, &z[0])) return false;
    height = z[0];
    return true;
}

}
