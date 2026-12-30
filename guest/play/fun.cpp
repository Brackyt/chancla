#include "make.h"
#include "menu.h"
#include "world.h"

namespace chancla {

int world::fireworks, world::moneyRain, world::party, world::launchPad, world::carRain;

namespace {

using namespace world;

constexpr uint32_t moneyFile = 0x4f527c3c, moneyEffect = 0x9ba6bac9;
uint64_t rocketAt, moneyAt, rainAt;
constinit Made<24> rained = {};

bool isOn() { return fireworks || moneyRain || party || launchPad || carRain || rained.count; }

Vec around(const Now& n, float near, float far) {
    const float angle = chance() * 2 * pi, d = near + (far - near) * chance();
    return n.place + Vec{cosine(angle) * d, sine(angle) * d, 0};
}

void fell(Handle h, int) {
    if (!h) return;
    if (rained.count == size(rained.list)) rained.drop(0);
    rained.add(h);
    native(Fact::Wake, h);
    turn(h, {chance() * 6, chance() * 6, chance() * 6}, {0, 0, -12});
}

void frame(const Now& n) {
    if (fireworks && n.ms > rocketAt) {
        rocketAt = n.ms + 260 + static_cast<uint64_t>(chance() * 500);
        native(Fact::Explode, around(n, 45, 90) + Vec{0, 0, 45 + chance() * 35}, 21, 0, 1.0f, true, false, 0.0f);
    }
    if (moneyRain && n.ms > moneyAt) {
        moneyAt = n.ms + 350;
        if (!native<bool>(Fact::FxLoaded, moneyFile)) native(Fact::FxLoad, moneyFile);
        else native(Fact::FxChoose, moneyFile), native(Fact::FxAt, moneyEffect, around(n, 1, 7) + Vec{0, 0, 5}, Vec{}, 1.2f, 0, 0, 0, 0, 0);
    }
    if (party) {
        // Lights in turning colours over everybody's heads.
        const float t = static_cast<float>(n.ms % 100000) / 1000;
        for (int i = 0; i < 4; i++) {
            const float a = t * 1.7f + static_cast<float>(i) * pi / 2, c = t * 3 + static_cast<float>(i);
            const auto part = [&](float shift) { return static_cast<int>(128 + 127 * sine(c + shift)); };
            native(Fact::LightNow, n.place + Vec{cosine(a) * 6, sine(a) * 6, 3}, part(0), part(2.1f), part(4.2f), 14.0f, 9.0f);
        }
    }
    if (launchPad) {
        // Whoever comes close goes up.
        static Near cars[6];
        const int count = nearest(Kind::Car, n.place, 7, cars, size(cars), [&](Thing t) { return t != n.carThing && t.isStreet(); });
        for (int i = 0; i < count; i++) {
            const Handle h = handleOf(cars[i].thing);
            const Vec v = velocityOf(h);
            if (v.z > 3) continue;
            native(Fact::Wake, h);
            setVelocity(h, {v.x, v.y, 17});
            native(Fact::SetSpin, h, Vec{chance() * 4 - 2, chance() * 4 - 2, 0});
        }
    }
    static constexpr uint64_t models[] = {0x80e3e11fe143afd4, 0xb8a9409bd69c586c, 0xc6886898e7aae4af};
    if (carRain && n.ms > rainAt && maker::waiting() == 0) {
        rainAt = n.ms + 1200;
        maker::add({.kind = Kind::Car, .model = models[static_cast<int>(chance() * 2.99f)], .place = around(n, 6, 22) + Vec{0, 0, 26}, .heading = 0, .done = fell});
    }
    if (!carRain && rained.count) rained.clear(2);
}

bool stop() {
    fireworks = moneyRain = party = launchPad = carRain = 0;
    return rained.clear();
}

}

const Power funPower = {"Fun", isOn, frame, stop};

void world::launchAll() {
    const Now& n = powers::now();
    static Near cars[24];
    const int count = nearest(Kind::Car, n.place, 70, cars, size(cars), [&](Thing t) { return t != n.carThing; });
    for (int i = 0; i < count; i++) {
        const Handle h = handleOf(cars[i].thing);
        native(Fact::Wake, h);
        setVelocity(h, velocityOf(h) + Vec{0, 0, 14 + chance() * 8});
        native(Fact::SetSpin, h, Vec{chance() * 5 - 2.5f, chance() * 5 - 2.5f, chance() * 3});
    }
    say("Launched", count, " vehicles");
}

void world::strike() {
    const Now& n = powers::now();
    native(Fact::Explode, n.place + ahead(n.heading) * 25, 40, 0, 1.0f, true, false, 1.0f);
    say("Explosion", "25 m ahead");
}


}
