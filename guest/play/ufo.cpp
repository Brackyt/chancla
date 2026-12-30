// Your vehicle as a flying saucer: two large dishes around it, lights that run around the rim, and a beam that lifts what is
// under it. It flies as the flying car does.
#include "make.h"
#include "menu.h"
#include "parts.h"
#include "toys.h"

namespace chancla {

int toys::ufo, toys::ufoBeam = 1;

namespace {

using namespace toys;

constexpr uint64_t dish = 0x66ce2174d1ba185c, ball = 0x3cb6dd7df00efd30;
constexpr int dishes = 2, balls = 8, pieces = dishes + balls;

Handle piece[pieces], car;
int have, asked;
bool hides, wasFlying;
Handle beamed[6];
int beamedCount;

void came(Handle h, int tag) {
    if (!h) return void(ufo = 0);
    if (!ufo || !car || exists(piece[tag])) return remove(h);
    piece[tag] = h, have++;
    native(Fact::Collision, h, false, true, false);
}

void takeOff() {
    maker::cancel(came);
    for (Handle& p : piece) {
        if (!exists(p)) { p = {}; continue; }
        native(Fact::Detach, p, true, false);
        remove(p), p = {};
    }
    if (exists(car) && hides) native(Fact::AlphaEnd, car), native(Fact::Visible, car, true);
    if (car && !wasFlying) flying = 0;
    car = {}, have = asked = 0, hides = false, beamedCount = 0;
}

void build(const Now& n) {
    car = n.car, wasFlying = flying != 0, flying = 1;
    for (int i = 0; i < pieces; i++)
        if (!maker::add({.kind = Kind::Object, .model = i < dishes ? dish : ball, .place = n.place + Vec{0, 0, 6 + static_cast<float>(i)}, .heading = n.heading, .tag = i, .done = came})) return void(ufo = 0);
    asked = pieces;
    say("UFO", "one moment");
}

// All pieces are there: around the vehicle, which nobody sees any more.
void assemble(const Now& n) {
    for (const Handle& p : piece)
        if (!exists(p)) return void(ufo = 0); // one was lost on the way
    const Thing d = thingOf(piece[0]);
    const Vec wide = d.high() - d.low();
    const float radius = clamp(most(wide.x, wide.y) / 2, 1, 6), middle = (d.high().z + d.low().z) / 2;
    for (int i = 0; i < pieces; i++) {
        Vec at, angles;
        if (i < dishes) at = {0, 0, (i ? 0.35f : -0.1f) + (i ? middle : -middle)}, angles = {i ? pi : 0.0f, 0, 0};
        else {
            const float a = 2 * pi * static_cast<float>(i - dishes) / balls;
            at = {cosine(a) * radius, sine(a) * radius, 0.1f};
        }
        native(Fact::Attach, piece[i], n.car, -1, at, angles, false, false, false, false, 2);
    }
    native(Fact::Alpha, n.car, 0, false);
    hides = true;
    say("UFO", "left stick back: up. Hold L3 for the beam");
}

void beam(const Now& n) {
    const Vec from = n.carThing.place();
    float ground = from.z - 40;
    surfaceBelow(from - Vec{0, 0, 2}, ground);
    if (from.z - ground < 4 || from.z - ground > 90) return;
    for (int i = 0; i < 5; i++) native(Fact::LightNow, Vec{from.x, from.y, mix(ground + 0.6f, from.z - 1.5f, static_cast<float>(i) / 4)}, 120, 255, 160, 9.0f, 16.0f);
    static Near near[6];
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    int held = 0;
    for (const Kind kind : kinds) {
        const Vec middle = {from.x, from.y, (from.z + ground) / 2};
        const int found = nearest(kind, middle, (from.z - ground) / 2 + 8, near, size(near), [&](Thing t) {
            const Vec o = t.place();
            return t != n.carThing && t != n.body && (kind == Kind::Car || t.isOut()) && (Vec{o.x, o.y, 0} - Vec{from.x, from.y, 0}).size() < 7;
        });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(near[i].thing);
            bool isNew = true;
            for (int k = 0; k < beamedCount; k++) isNew = isNew && beamed[k] != h;
            if (isNew) {
                if (kind == Kind::Person) knockOver(h);
                native(Fact::Wake, h);
                if (beamedCount == size(beamed)) beamedCount = 0;
                beamed[beamedCount++] = h;
            }
            const float below = from.z - 4 - near[i].place.z;
            const Vec in = (Vec{from.x, from.y, 0} - Vec{near[i].place.x, near[i].place.y, 0}) * 1.5f;
            setVelocity(h, Vec{in.x + n.velocity.x, in.y + n.velocity.y, clamp(below * 1.2f, -6, 9) + n.velocity.z});
            native(Fact::SetSpin, h, Vec{0.4f, 0.3f, 1.2f});
            held++;
        }
    }
    if (held) showScore("In the beam", static_cast<float>(held), "");
}

void frame(const Now& n) {
    if (car && (!ufo || car != n.car || n.isDead)) return takeOff(), void(ufo = ufo && !n.isDead);
    if (!ufo || !n.isDriving) return;
    if (!asked) return build(n);
    if (have < pieces) return;
    if (!hides) assemble(n);
    // Lights that run around the rim.
    const float t = static_cast<float>(n.ms % 100000) / 1000;
    static constexpr int colours[][3] = {{255, 60, 200}, {60, 200, 255}, {120, 255, 80}, {255, 180, 40}};
    for (int i = 0; i < 4; i++) {
        const float a = t * 3.5f + static_cast<float>(i) * pi / 2;
        native(Fact::LightNow, n.carThing.world({cosine(a) * 3, sine(a) * 3, -0.4f}), colours[i][0], colours[i][1], colours[i][2], 6.0f, 12.0f);
    }
    if (ufoBeam && (pad::held() & button::l3)) beam(n);
}

}

const Power ufoPower = {"UFO", [] { return ufo || car; }, frame, [] { return ufo = 0, takeOff(), true; }};

}
