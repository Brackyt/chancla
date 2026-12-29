#include "cars.h"
#include "catalog.h"
#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::dominoes = 12;

namespace {

constexpr int most_ = 24;
constexpr float gap = 3.4f;

struct Stone {
    Handle car;
    bool hasFallen;
};
constinit Stone line[most_] = {};
int asked, placed, fallen;
Vec start_;
float heading;
uint64_t tippedAt;
bool isTipping;

Vec placeFor(int i) {
    // A gentle bend, so that the camera sees all of them.
    const float along = static_cast<float>(i) * gap, bend = along * along * 0.0045f;
    return start_ + ahead(heading) * along + beside(heading) * bend;
}

void stand(Handle h, int i) {
    if (!h) return void(asked--);
    if (i >= most_ || line[i].car) return remove(h);
    const Thing t = thingOf(h);
    Vec to = placeFor(i);
    float ground;
    if (surfaceBelow(to + Vec{0, 0, 3}, ground)) to.z = ground;
    to.z -= t.low().y; // it stands on its tail
    hold(h, true);
    setPlace(h, to);
    turn(h, {pi / 2 - 0.02f, 0, heading}, {});
    line[i] = {h, false};
    placed++;
}

void tip(const Now& n, int i) {
    Stone& s = line[i];
    if (s.hasFallen || !exists(s.car)) return;
    s.hasFallen = true, fallen++;
    toys::isRecord(toys::bestDominoes, static_cast<float>(fallen));
    hold(s.car, false);
    native(Fact::Wake, s.car);
    const Vec push = ahead(heading);
    setVelocity(s.car, push * 2.6f);
    native(Fact::SetSpin, s.car, beside(heading) * -1.9f); // over forwards
    (void)n;
}

void frame(const Now& n) {
    if (placed < asked) return showScore("Dominoes", static_cast<float>(placed), "", true);
    if (!isTipping) return;
    for (int i = 0; i + 1 < asked; i++) {
        if (!line[i].hasFallen || line[i + 1].hasFallen || !exists(line[i].car)) continue;
        // The next one goes when this one has come far enough to touch it.
        if (thingOf(line[i].car).forward().z < 0.72f || n.ms - tippedAt > 900) tip(n, i + 1), tippedAt = n.ms;
        break;
    }
    showScore("Dominoes", static_cast<float>(fallen), "", true);
    if (fallen >= asked && n.ms - tippedAt > 1500) {
        isTipping = false;
        celebrate("Dominoes", static_cast<float>(fallen), " fell");
        world::slow(0.5f, 700);
    }
}

bool clear() {
    maker::cancel(stand);
    int left = 4;
    for (Stone& s : line)
        if (s.car && left-- > 0) remove(s.car), s = {};
    asked = placed = fallen = 0, isTipping = false;
    for (const Stone& s : line)
        if (s.car) return false;
    return true;
}
bool isClearing;

}

const Power dominoPower = {"Dominoes", [] { return asked > 0 || isClearing; }, [](const Now& n) {
                               if (isClearing) isClearing = !clear();
                               else frame(n);
                           },
                           clear};

void toys::buildDominoes() {
    const Now& n = powers::now();
    if (asked) return say("Dominoes", placed < asked ? "still being built" : "tip them, or clear them first");
    static constexpr uint16_t groups[] = {4, 5, 6}; // sedans, compacts, SUVs: no motorcycles, no tanks
    heading = n.heading, start_ = n.place + ahead(heading) * 12, isTipping = false, fallen = placed = 0;
    int row = static_cast<int>(chance() * 300);
    for (int i = 0; i < dominoes && i < most_; i++) {
        const auto fits = [&](int r) { const uint16_t g = vehicles.rows[r].group; return g == groups[0] || g == groups[1] || g == groups[2]; };
        do row = (row + 7) % vehicles.count;
        while (!fits(row));
        if (maker::add({.kind = Kind::Car, .model = vehicles.rows[row].key, .place = placeFor(i), .heading = heading, .tag = i, .done = stand})) asked++;
    }
    say("Dominoes", asked, " cars, one moment");
}
void toys::tipDominoes() {
    if (!asked || placed < asked) return say("Dominoes", asked ? "still being built" : "build them first");
    isTipping = true, tippedAt = nowMs();
    tip(powers::now(), 0);
}
void toys::clearDominoes() { isClearing = true; }

}
