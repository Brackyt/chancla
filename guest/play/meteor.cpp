// Burning cars that fall from the sky.
#include "make.h"
#include "menu.h"
#include "toys.h"

namespace chancla {

int toys::meteors, toys::meteorOften = 1, toys::meteorAim;
constexpr const char* const toys::meteorOftens[] = {"Now and then", "Often", "The end of the world"};
constexpr const char* const toys::meteorAims[] = {"Around you", "Right at you"};

namespace {

using namespace toys;

constexpr uint64_t models[] = {0x2c2aed8cdc208c27, 0x81c17fd1616d25f4, 0x4c4015feb328af2c, 0x6ca96923a869ba29};
constexpr uint32_t pauses[] = {3500, 1300, 350};
constexpr int most_ = 10;
constexpr float fast = 52, high = 85;

struct Rock {
    Handle car;
    uint64_t since, hitAt; // 0: still falls
};
constinit Rock rocks[most_] = {};
int count;
uint64_t nextAt;

// Where one is to come down. Never on somebody who did not ask for it.
Vec target(const Now& n) {
    const float angle = chance() * 2 * pi, far = meteorAim ? chance() * 4 : 20 + chance() * 45;
    Vec to = n.place + n.velocity * (high / fast + 0.3f) + Vec{cosine(angle) * far, sine(angle) * far, 0};
    float ground;
    to.z = surfaceBelow(to + Vec{0, 0, 40}, ground) ? ground : n.place.z;
    return to;
}
Vec slant() {
    const float angle = chance() * 2 * pi;
    return Vec{cosine(angle) * 0.45f, sine(angle) * 0.45f, 1};
}

void drop(int i) { remove(rocks[i].car), rocks[i] = rocks[--count]; }

void came(Handle h, int) {
    if (!h) return void(meteors = 0);
    if (!meteors) return remove(h);
    if (count == most_) drop(0);
    const Now& n = powers::now();
    const Vec from = slant(), to = target(n);
    setPlace(h, to + from * high);
    native(Fact::Wake, h);
    turn(h, {chance() * 6 - 3, 0, chance() * 6 - 3}, from.unit() * -fast);
    native(Fact::SetSpin, h, Vec{chance() * 6 - 3, chance() * 6 - 3, chance() * 4 - 2});
    native(Fact::Burn, h, 1.0f, 0, 0);
    rocks[count++] = {h, n.ms, 0};
}

void frame(const Now& n) {
    if (meteors && !n.isDead && !n.inScene && n.ms > nextAt && maker::waiting() == 0) {
        nextAt = n.ms + pauses[meteorOften] + static_cast<uint64_t>(chance() * static_cast<float>(pauses[meteorOften]));
        maker::add({.kind = Kind::Car, .model = models[static_cast<int>(chance() * 3.99f)], .place = n.place + Vec{chance() * 40 - 20, chance() * 40 - 20, high}, .heading = 0, .done = came});
    }
    for (int i = 0; i < count; i++) {
        Rock& r = rocks[i];
        if (!exists(r.car)) {
            rocks[i--] = rocks[--count];
            continue;
        }
        if (r.hitAt) {
            if (n.ms - r.hitAt > (meteors ? 9000 : 0)) drop(i--);
            continue;
        }
        const Vec at = placeOf(r.car), v = velocityOf(r.car);
        native(Fact::LightNow, at, 255, 120, 30, 26.0f, 22.0f);
        const uint64_t age = n.ms - r.since;
        const bool isDown = native<float>(Fact::HeightAbove, r.car, false) < 1.8f || (age > 200 && v.size() < fast * 0.6f);
        if (!isDown && age < 6000) continue;
        r.hitAt = n.ms;
        setVelocity(r.car, v * 0.2f); // or it would slide on for a long way
        // Somebody may have driven under it meanwhile.
        const float far = (at - n.place).size();
        const bool isHarmless = !meteorAim && far < 13;
        native(Fact::Explode, at, isHarmless ? 12 : 0, 0, isHarmless ? 0.1f : 1.0f, true, false, clamp(1.3f - far / 60, 0, 1));
        if (!isHarmless) native(Fact::CarExplode, r.car, true, false, Handle{});
    }
    if (count && meteors) showScore("Meteors", static_cast<float>(count), "");
}

bool stop() {
    meteors = 0;
    maker::cancel(came);
    for (int left = 4; count && left > 0; left--) drop(count - 1);
    return count == 0;
}

}

const Power meteorPower = {"Meteor cars", [] { return meteors || count; }, frame, stop};

}
