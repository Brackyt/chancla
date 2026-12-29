// Bowling with ten cars that stand on their tails. The ball is whatever comes: the player's own vehicle, or one that is thrown.
#include "bowling.h"
#include "cars.h"
#include "menu.h"
#include "toys.h"

namespace chancla {

namespace {

using namespace toys;

constexpr int pins = 10;
constexpr uint64_t model = 0x2c2aed8cdc208c27; // Dinka Blista, small and light
constexpr float gapAlong = 3.4f, gapAside = 3.9f, lane = 30, touching = 2.3f;
constexpr int mostPushes = 5;

struct Pin {
    Handle car;
    bool isLoose, isDown;
    Vec push;       // what it got when it was let go
    uint64_t next;  // when to see whether that did anything
    int pushes;
};
constinit Pin pin[pins] = {};
constinit Bowling match = {};
int here;
Vec head; // of the first pin, on the ground
float heading;
enum class Phase { Off, Coming, Ready, Rolling, Counted } state;
bool wantsAll, isClearing, wasFar;
uint64_t hitAt, toldAt;
float ballSpeed;
int strikes;

Vec spotOf(int i) { // 1, 2, 3 and 4 in a row
    int row = 0;
    while (i > row) i -= ++row;
    return head + ahead(heading) * (static_cast<float>(row) * gapAlong) + beside(heading) * ((static_cast<float>(i) - static_cast<float>(row) / 2) * gapAside);
}

void stand(int i) {
    const Handle h = pin[i].car;
    if (!exists(h)) return;
    Vec to = spotOf(i);
    float ground;
    if (surfaceBelow(to + Vec{0, 0, 3}, ground)) to.z = ground;
    to.z -= thingOf(h).low().y; // it stands on its tail
    native(Fact::CarFix, h);
    hold(h, true);
    setPlace(h, to);
    turn(h, {pi / 2 - 0.02f, 0, heading}, {});
    pin[i].isLoose = pin[i].isDown = false, pin[i].pushes = 0;
}

// Those that fell wait in a row behind, as nobody should drive over them.
void park(int i) {
    const Handle h = pin[i].car;
    if (!exists(h)) return;
    Vec to = head + ahead(heading) * 30 + beside(heading) * ((static_cast<float>(i) - 4.5f) * 2.8f);
    float ground;
    if (surfaceBelow(to + Vec{0, 0, 3}, ground)) to.z = ground;
    hold(h, true);
    setPlace(h, to - Vec{0, 0, thingOf(h).low().z});
    turn(h, {0, 0, turned(heading + pi)}, {});
    pin[i].isLoose = false;
}

void came(Handle h, int i) {
    if (!h) return void(isClearing = true);
    if (isClearing || state != Phase::Coming || pin[i].car) return remove(h);
    pin[i].car = h, here++;
    cars::paint(h, 1, 16); // white
    stand(i);
    if (here == pins) state = Phase::Ready, wasFar = false, say("Bowling", "ready. You are the ball");
}

bool isPin(Thing t) {
    for (const Pin& p : pin)
        if (p.car && thingOf(p.car) == t) return true;
    return false;
}

void push(const Now& n, Pin& p) {
    p.next = n.ms + 200, p.pushes++;
    hold(p.car, false);
    native(Fact::Wake, p.car);
    const float speed = p.push.flat();
    const Vec way = speed > 1 ? Vec{p.push.x, p.push.y, 0} * (1 / speed) : ahead(heading), side = {way.y, -way.x, 0};
    setVelocity(p.car, way * (speed * 0.7f) + Vec{0, 0, least(speed * 0.12f, 5.0f)});
    native(Fact::SetSpin, p.car, side * -clamp(speed * 0.12f, 1.4f, 4));
}

// A held pin would stop the ball like a wall. So it is let go just before something touches it, and given a push.
void letGo(const Now& n, int i, const Vec& v) {
    Pin& p = pin[i];
    p.isLoose = true, p.push = v, p.pushes = 0;
    if (exists(p.car)) push(n, p);
    if (state != Phase::Ready) return;
    state = Phase::Rolling, hitAt = n.ms, ballSpeed = n.car ? n.velocity.flat() : 0;
}

// Touched, and it stands there as if nothing had been: once more, and harder.
void pushAgain(const Now& n) {
    for (Pin& p : pin) {
        if (!p.isLoose || p.isDown || p.pushes == 0 || p.pushes >= mostPushes || n.ms < p.next || !exists(p.car)) continue;
        if (thingOf(p.car).forward().z < 0.93f || velocityOf(p.car).size() > 1.5f) { p.pushes = mostPushes; continue; }
        const float speed = p.push.flat();
        p.push = speed > 1 ? p.push * (most(speed * 1.3f, 9.0f) / speed) : ahead(heading) * 9;
        push(n, p);
        report("bowling: a pin did not go, push number ", "", p.pushes);
    }
}

void hit(const Now& n) {
    struct Body { Vec tail, nose, speed; };
    static Near near[12];
    static Body body[pins + size(near)];
    int bodies = 0;
    const auto add = [&](Thing t, const Vec& v) {
        // From where its hind end is to where its front will be, whichever way round it flies.
        const Vec soon = v * 0.07f, a = t.world({0, t.low().y, 0}), b = t.world({0, t.high().y, 0});
        const bool isForwards = (b - a).dot(v) >= 0;
        body[bodies++] = {isForwards ? a : b, (isForwards ? b : a) + soon, v};
    };
    const int found = nearest(Kind::Car, head + ahead(heading) * 5, 24, near, size(near), [](Thing t) { return !isPin(t); });
    for (int i = 0; i < found; i++)
        if (const Vec v = velocityOf(handleOf(near[i].thing)); v.size() > 1.5f) add(near[i].thing, v);
    for (const Pin& p : pin)
        if (p.isLoose && exists(p.car)) add(thingOf(p.car), velocityOf(p.car));
    for (int i = 0; i < pins; i++) {
        if (pin[i].isLoose || pin[i].isDown || !exists(pin[i].car)) continue;
        const Vec place = placeOf(pin[i].car);
        // Somebody took it away with the gravity gun.
        if ((place - spotOf(i)).flat() > 1.5f) { letGo(n, i, {}), pin[i].pushes = mostPushes; continue; }
        for (int b = 0; b < bodies; b++) {
            // How near the line from its tail to its nose comes to the pin, seen from above.
            const Vec whole_ = body[b].nose - body[b].tail, d = place - body[b].tail;
            const float length = whole_.x * whole_.x + whole_.y * whole_.y, part = length > 0.01f ? clamp((d.x * whole_.x + d.y * whole_.y) / length, 0, 1) : 0;
            const Vec off = d - whole_ * part;
            if (off.flat() > touching || size(off.z) > 4) continue;
            letGo(n, i, body[b].speed);
            break;
        }
    }
}

int judge() {
    int down = 0;
    for (int i = 0; i < pins; i++) {
        Pin& p = pin[i];
        if (p.isDown) continue;
        const Thing t = exists(p.car) ? thingOf(p.car) : Thing();
        if (t && !p.isLoose) continue;
        if (!t || t.forward().z < 0.75f || (t.place() - spotOf(i)).flat() > 1.5f) p.isDown = true, down++;
    }
    return down;
}

// Vehicles that were thrown lie where the pins have to stand. They come back beside the lane, on the side of the player.
void returnBalls(const Now& n) {
    static Near near[6];
    const int found = nearest(Kind::Car, head + ahead(heading) * 5, 11, near, size(near), [&](Thing t) { return !isPin(t) && t != n.carThing; });
    for (int i = 0; i < found; i++) {
        const Handle h = handleOf(near[i].thing);
        if (!h || native<Handle>(Fact::CarSeat, h, -1)) continue;
        Vec to = head - ahead(heading) * 12 + beside(heading) * (9 + 3.0f * static_cast<float>(i));
        float ground;
        to.z = surfaceBelow(to + Vec{0, 0, 3}, ground) ? ground : head.z;
        setPlace(h, to - Vec{0, 0, near[i].thing.low().z});
        turn(h, {0, 0, heading}, {});
        native(Fact::SetSpin, h, Vec{});
    }
}

void count(int down) {
    wantsAll = match.add(down);
    state = Phase::Counted;
    if (match.isStrike()) strikes++, celebrate(strikes > 1 ? "Strikes in a row" : "Strike", static_cast<float>(strikes), "");
    else if (match.isSpare()) strikes = 0, celebrate("Spare", 10, " pins");
    else strikes = wantsAll ? 0 : strikes, celebrate(down ? "Pins" : "Gutter", static_cast<float>(down), "");
    if (!match.isOver()) return;
    const auto total = static_cast<float>(match.total());
    celebrate(isRecord(bestBowling, total) ? "Best game ever" : "Game over", total, " points");
    strikes = 0;
}

bool clear() {
    maker::cancel(came);
    int left = 4;
    for (Pin& p : pin)
        if (p.car && left-- > 0) remove(p.car), p = {};
    here = 0, state = Phase::Off, isClearing = false;
    for (const Pin& p : pin) isClearing = isClearing || p.car;
    return !isClearing;
}

void frame(const Now& n) {
    if (isClearing) return void(clear());
    const Vec d = n.place - head;
    const float along = d.dot(ahead(heading)), aside = d.dot(beside(heading)), far = d.flat();
    if (state == Phase::Coming) return showScore("Bowling", static_cast<float>(here), " pins");
    if (far > 500) return void(isClearing = true); // nobody comes back
    char round[24];
    match.isOver() ? void(Text(round) << "game over") : void(Text(round) << match.frame() << " of 10");
    showScore("Bowling", round), showScore("Points", static_cast<float>(match.total()), "");
    switch (state) {
    case Phase::Ready:
        if (along < -lane * 0.6f) wasFar = true;
        hit(n);
        // Past them without a touch is a throw too.
        if (state == Phase::Ready && n.car && wasFar && along > gapAlong * 3 + 6 && size(aside) < 25) wasFar = false, count(0);
        break;
    case Phase::Rolling: {
        hit(n), pushAgain(n);
        // A ball is heavier than its pins.
        const float speed = n.velocity.flat();
        if (n.car && n.ms - hitAt < 900 && ballSpeed > 8 && speed > 2 && speed < ballSpeed * 0.8f && n.carThing.up().z > 0.6f) setVelocity(n.car, n.velocity * (ballSpeed * 0.8f / speed));
        if (n.ms - hitAt > 4000) count(judge());
        break;
    }
    case Phase::Counted:
        hit(n), pushAgain(n);
        // Not while somebody is still in between. On foot nobody has to go far.
        if ((d - ahead(heading) * 5).flat() < (n.car ? 17.0f : 10.5f)) {
            if (n.ms - toldAt > 4000) toldAt = n.ms, say("Bowling", "step back, then they stand up again");
            break;
        }
        returnBalls(n);
        for (int i = 0; i < pins; i++) wantsAll || !pin[i].isDown ? stand(i) : park(i);
        state = Phase::Ready, wasFar = false;
        break;
    default: break;
    }
}

}

const Power bowlPower = {"Bowling", [] { return state != Phase::Off || isClearing; }, frame, clear};

void toys::bowl() {
    const Now& n = powers::now();
    if (isClearing || state == Phase::Coming) return say("Bowling", "one moment");
    heading = n.heading, head = n.place + ahead(heading) * (45 + (n.car ? n.velocity.size() * 2 : 0));
    float ground;
    if (surfaceBelow(head + Vec{0, 0, 4}, ground)) head.z = ground;
    match = {}, strikes = 0, wasFar = true;
    bool areThere = state != Phase::Off;
    for (const Pin& p : pin) areThere = areThere && exists(p.car);
    if (areThere) {
        for (int i = 0; i < pins; i++) stand(i);
        return state = Phase::Ready, say("Bowling", "a new game, in front of you");
    }
    if (state != Phase::Off) return isClearing = true, say("Bowling", "some are gone. Once more, please");
    state = Phase::Coming, here = 0;
    for (int i = 0; i < pins; i++)
        if (!maker::add({.kind = Kind::Car, .model = model, .place = spotOf(i), .heading = heading, .tag = i, .done = came})) return isClearing = true, say("Bowling", maker::lastProblem());
    say("Bowling", "ten cars, one moment");
}
void toys::bowlAway() { isClearing = isClearing || state != Phase::Off, say("Bowling", "gone"); }

}
