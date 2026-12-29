// Two toys that need no things of their own: traffic that parts, and a vehicle that skips over water.
#include "menu.h"
#include "toys.h"

namespace chancla {

int toys::parting, toys::stone;

namespace {

using namespace toys;

// ---- the traffic ahead slides to both sides
constexpr float lane = 7.5f, far_ = 85;

int part(const Now& n) {
    static Near cars[20];
    const Thing me = n.moverThing();
    const Vec forward = Vec{me.forward().x, me.forward().y, 0}.unit(), right = {forward.y, -forward.x, 0}, middle = n.place + forward * (far_ * 0.5f);
    const int count = nearest(Kind::Car, middle, far_ * 0.6f, cars, size(cars), [&](Thing t) { return t != n.carThing; });
    int moved = 0;
    for (int i = 0; i < count; i++) {
        const Vec d = cars[i].place - n.place;
        const float x = d.dot(right), y = d.dot(forward);
        if (y < 3 || y > far_ || size(x) > lane || size(d.z) > 7) continue;
        const Handle h = handleOf(cars[i].thing);
        const Vec v = velocityOf(h);
        const float side = x >= 0 ? 1 : -1, still = 1 - size(x) / lane, late = clamp(1.3f - y / far_, 0.3f, 1);
        native(Fact::Wake, h);
        setVelocity(h, forward * (v.dot(forward) * 0.8f) + right * (side * (4 + 13 * still) * late) + Vec{0, 0, v.z < 1 && still > 0.3f ? 1.1f : v.z});
        moved++;
    }
    return moved;
}
void frame(const Now& n) {
    if (const int moved = part(n); moved > 5) showScore("Making way", static_cast<float>(moved), "");
}

// ---- skipping over water
int skips;
Vec first;
uint64_t skippedAt;

void endOfSkips() {
    if (skips >= 2) {
        const float way = (powers::now().place - first).flat();
        if (isRecord(bestSkips, static_cast<float>(skips)) && skips > 2) celebrate("New record", static_cast<float>(skips), " skips");
        else celebrate("Skipped", way, " m");
        isRecord(bestSkipWay, way);
    }
    skips = 0;
}

void skip(const Now& n) {
    if (!stone || !n.car) return endOfSkips();
    float water;
    const Vec at = n.carThing.place();
    const bool isOverWater = waterAt(at, water);
    if (skips) showScore("Skips", static_cast<float>(skips), "", true);
    if (skips && (!isOverWater || n.ms - skippedAt > 5000)) return endOfSkips();
    if (!isOverWater || at.z > water + 0.75f || n.velocity.z > 1.5f || n.ms - skippedAt < 220) return;
    const float speed = n.velocity.flat();
    if (speed < 13) return endOfSkips();
    if (!skips++) first = at;
    skippedAt = n.ms;
    // Flat and fast goes far, every touch costs a little. It keeps its nose up.
    setPlace(n.car, {at.x, at.y, water + 0.9f});
    setVelocity(n.car, {n.velocity.x * 0.955f, n.velocity.y * 0.955f, clamp(speed * 0.17f, 3.2f, 9.5f)});
    native(Fact::SetSpin, n.car, n.carThing.right() * 0.5f);
    native(Fact::Explode, Vec{at.x, at.y, water}, 48, 0, 0.0f, true, false, 0.0f); // the splash
}

}

const Power partingPower = {"Red Sea", [] { return parting != 0; }, frame, [] { return parting = 0, true; }};
const Power stonePower = {"Skipping stone", [] { return stone || skips; }, skip, [] { return stone = 0, skips = 0, true; }};

void toys::makeWay(const Now& n) {
    if (!parting) part(n);
}

}
