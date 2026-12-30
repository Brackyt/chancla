#include "cars.h"
#include "catalog.h"
#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::dominoes = 12;

namespace {

constexpr int most_ = 24;
constexpr float gap = 3.4f, bend = 0.045f; // from one to the next, and how much each is turned, so that the camera sees all

struct Spot {
    Vec place;
    float heading;
};
struct Stone {
    Handle car;
    bool hasFallen;
};
constinit Stone line[most_] = {};
int asked, placed, fallen, nudges;
Vec start_;
float heading, room_; // room: from the falling one to the next, in the last frame
uint64_t tippedAt;
bool isTipping;

Spot spotFor(int i) {
    Spot s = {start_, heading};
    for (; i > 0; i--) s.place += ahead(s.heading - bend / 2) * gap, s.heading -= bend;
    return s;
}

void stand(Handle h, int) {
    if (!h) return void(asked = most(0, asked - 1));
    const int i = placed;
    if (i >= most_ || line[i].car) return remove(h);
    const Thing t = thingOf(h);
    const Spot spot = spotFor(i);
    Vec to = spot.place;
    float ground;
    if (surfaceBelow(to + Vec{0, 0, 3}, ground)) to.z = ground;
    to.z -= t.low().y; // it stands on its tail
    hold(h, true);
    setPlace(h, to);
    turn(h, {pi / 2 - 0.02f, 0, spot.heading}, {});
    line[i] = {h, false};
    placed++;
}

// Over the edge of its tail, as if it was hit: all of it turns around that edge.
void topple(Handle h, float to, float spin) {
    const Vec low = thingOf(h).low();
    setVelocity(h, ahead(to) * (spin * -low.y) + Vec{0, 0, spin * -low.z});
    native(Fact::SetSpin, h, beside(to) * -spin);
}

void tip(const Now& n, int i, float spin) {
    tippedAt = n.ms, room_ = -1, nudges = 0;
    Stone& s = line[i];
    s.hasFallen = true, fallen++;
    toys::isRecord(toys::bestDominoes, static_cast<float>(fallen));
    if (!exists(s.car)) return;
    hold(s.car, false);
    native(Fact::Wake, s.car);
    topple(s.car, spotFor(i).heading, spin);
}

// The next one is held in its place, and would stop the falling one like a wall. So it is let go just before it is hit.
bool isHit(const Now& n, int i) {
    if (!exists(line[i].car) || !exists(line[i + 1].car)) return true;
    const Thing falling = thingOf(line[i].car), next = thingOf(line[i + 1].car);
    const float to = spotFor(i).heading;
    // It falls onto its wheels: its nose, at the lower side, comes first. It meets the bonnet of the next one.
    const Vec nose = falling.world({0, falling.high().y, falling.low().z}), bonnet = next.world({0, next.high().y, mix(next.low().z, next.high().z, 0.7f)});
    const float room = (bonnet - nose).dot(ahead(to)), before = room_, up = falling.forward().z;
    room_ = room;
    if (before < 0 || n.gameSeconds <= 0) return false;
    const float closing = (before - room) / n.gameSeconds;
    if (room < 0.12f + closing * 0.05f || up < 0.72f) return true;
    const uint64_t since = n.ms - tippedAt;
    if (since > 80 && up < 0.985f && closing < 0.3f) return true; // it leans on the next one already
    if (since < 450 * static_cast<uint64_t>(nudges + 1) || closing > 0.5f) return false;
    if (++nudges > 2) return true;
    topple(line[i].car, to, 1.6f);
    return false;
}

void frame(const Now& n) {
    if (placed < asked) return showScore("Dominoes", static_cast<float>(placed), "", true);
    if (!isTipping) return;
    if (fallen > 0 && fallen < asked && isHit(n, fallen - 1)) tip(n, fallen, 1.3f);
    showScore("Dominoes", static_cast<float>(fallen), "", true);
    if (fallen >= asked && n.ms - tippedAt > 1500) {
        isTipping = false;
        celebrate("Dominoes", static_cast<float>(fallen), " fell");
        world::slow(0.5f, 700);
    }
}

bool isClearing;

bool clear() {
    maker::cancel(stand);
    int left = 4;
    for (Stone& s : line)
        if (s.car && left-- > 0) remove(s.car), s = {};
    asked = placed = fallen = 0, isTipping = false;
    isClearing = false;
    for (const Stone& s : line) isClearing = isClearing || s.car;
    return !isClearing;
}

}

const Power dominoPower = {"Dominoes", [] { return asked > 0 || isClearing; }, [](const Now& n) {
                               if (isClearing) clear();
                               else frame(n);
                           },
                           clear};

void toys::buildDominoes() {
    const Now& n = powers::now();
    if (isClearing) return say("Dominoes", "one moment");
    if (asked) return say("Dominoes", placed < asked ? "still being built" : "tip them, or clear them first");
    static constexpr uint16_t groups[] = {4, 5, 6}; // sedans, compacts, SUVs: no motorcycles, no tanks
    heading = n.heading, start_ = n.place + ahead(heading) * 12, isTipping = false, fallen = placed = 0;
    int row = static_cast<int>(chance() * 300);
    for (int i = 0; i < dominoes && i < most_; i++) {
        const auto fits = [&](int r) { const uint16_t g = vehicles.rows[r].group; return g == groups[0] || g == groups[1] || g == groups[2]; };
        do row = (row + 7) % vehicles.count;
        while (!fits(row));
        if (maker::add({.kind = Kind::Car, .model = vehicles.rows[row].key, .place = spotFor(i).place, .heading = spotFor(i).heading, .tag = i, .done = stand})) asked++;
    }
    say("Dominoes", asked, " cars, one moment");
}
void toys::tipDominoes() {
    if (!asked || placed < asked) return say("Dominoes", asked ? "still being built" : "build them first");
    if (isTipping || fallen) return say("Dominoes", "they fell already, clear them first");
    isTipping = true;
    tip(powers::now(), 0, 1.9f);
}
void toys::clearDominoes() { isClearing = true; }

}
