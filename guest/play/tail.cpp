#include "menu.h"
#include "toys.h"
#include "trail.h"
#include "world.h"

namespace chancla {

int toys::tail;

namespace {

using namespace toys;

constexpr int longest = 24;
constexpr float between = 1.2f; // two bumpers
constexpr uint64_t joining = 800, falling = 5000;

constinit Trail trail = {};
// The first one is right behind us. A new one comes in there, and the others drop back to make room.
constinit Wagon wagon[longest] = {};
int count;
Handle engine;
uint64_t lostAt;
bool isFlying;

void letGo() {
    for (int i = 0; i < count; i++)
        if (exists(wagon[i].car)) protect(wagon[i].car, false), native(Fact::PassEnd, wagon[i].car);
    if (engine && exists(engine)) native(Fact::PassEnd, engine);
    trail.clear(), count = 0, engine = {}, isFlying = false;
}

// Everybody goes up in the air.
void burst(const Now& n) {
    for (int i = 0; i < count; i++) {
        const Handle h = wagon[i].car;
        if (!exists(h)) continue;
        const float a = static_cast<float>(i) * 0.9f;
        native(Fact::PassEnd, h);
        setVelocity(h, {cosine(a) * 9, sine(a) * 9, 13 + chance() * 6});
        native(Fact::SetSpin, h, Vec{chance() * 5 - 2.5f, chance() * 5 - 2.5f, 0});
    }
    celebrate("Snake", static_cast<float>(count), " cars");
    lostAt = n.ms, isFlying = true;
}

void join(const Now& n) {
    if (count == longest || n.velocity.size() < 2) return;
    static Near close[4];
    const Vec size_ = n.carThing.high();
    const int found = nearest(Kind::Car, n.carThing.world({0, size_.y * 0.6f, 0}), size_.y + 3.4f, close, size(close), [&](Thing t) { return t != n.carThing && t.isStreet(); });
    for (int i = 0; i < found && count < longest; i++) {
        const Handle h = handleOf(close[i].thing);
        bool isIn = false;
        for (int k = 0; k < count; k++) isIn = isIn || wagon[k].car == h;
        if (isIn || !h) continue;
        keep(h);
        native(Fact::Wake, h);
        protect(h, true);
        native(Fact::PassThrough, n.car, h, false);
        for (int k = 0; k < count; k++) native(Fact::PassThrough, wagon[k].car, h, false); // the way may cross itself
        for (int k = count; k > 0; k--) wagon[k] = wagon[k - 1];
        wagon[0] = {h, between - n.carThing.low().y + close[i].thing.high().y, close[i].place, native<Vec>(Fact::Rotation, h, 2), n.ms}, count++;
        isRecord(bestTail, static_cast<float>(count));
        say("Snake", count, " cars");
    }
}

bool isOn() { return tail || count; }

void frame(const Now& n) {
    if (isFlying) {
        if (n.ms - lostAt > falling || !tail) letGo();
        return;
    }
    if (!tail || !n.car || (engine && engine != n.car)) return letGo();
    engine = n.car;
    const Vec forward = n.carThing.forward(), at = n.carThing.place() + n.carThing.up() * n.carThing.low().z;
    if (trail.points() && (at - trail.last()).size() > 40) letGo(), engine = n.car; // travelled
    const float speed = n.velocity.dot(forward), lean = clamp(native<Vec>(Fact::Rotation, n.car, 2).y, -0.45f, 0.45f);
    trail.remember(at, lean, speed < -0.5f, forward);
    join(n);
    if (n.gameSeconds <= 0) return;

    Trail::Reader path(trail, at, lean, forward);
    float place = -n.carThing.low().y;
    const float most_ = most(6.0f, n.velocity.size() * 0.5f) * n.gameSeconds;
    const float pace = speed < 0 ? -n.velocity.size() : n.velocity.size();
    for (int i = 0; i < count; i++) {
        Wagon& w = wagon[i];
        const Thing t = exists(w.car) ? thingOf(w.car) : Thing();
        if (!t) {
            for (int k = i + 1; k < count; k++) wagon[k - 1] = wagon[k];
            count--, i--;
            continue;
        }
        place += between + t.high().y;
        const float moved = clamp(place - w.behind, -most_, most_);
        w.behind += moved, place -= t.low().y;
        lead(n, w, t, path, pace - moved / n.gameSeconds, joining);
        // Bite your own tail and it is over. The first ones are always close, so they do not count.
        if (i >= 4 && n.ms - w.joinedAt > 3000 && speed > 0 && (t.place() - n.carThing.world({0, n.carThing.high().y, 0})).size() < 2.6f) return burst(n);
    }
    showScore("Snake", static_cast<float>(count), "");
    if (recordOf(bestTail) > 0) showScore("Longest", recordOf(bestTail), "");
}

}

const Power tailPower = {"Snake", isOn, frame, [] {
                             tail = 0;
                             return letGo(), true;
                         }};

}
