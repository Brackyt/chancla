// A drone with a camera. The player stands still meanwhile, and the sticks fly it. It drops things that go off where they land,
// lifts who or what is under it, and can be flown into something. The game never moves it by itself.
#include "make.h"
#include "menu.h"
#include "parts.h"
#include "player.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::drone, toys::droneView, toys::droneDrops, toys::droneCrash, toys::droneSpeed = 80, toys::droneRange = 600;
constexpr const char* const toys::droneViews[] = {"Behind it", "Its own camera"};
constexpr const char* const toys::droneLoads[] = {"Watermelon bombs", "Fire", "Fireworks", "Burning cars"};

namespace {

using namespace toys;

enum Load { bombs, fire, rockets, carLoad };
constexpr uint64_t droneModel = 0x755eadb389142843, caseModel = 0x1253c31c1605636a, discModel = 0x09988c074d0943b4, melonModel = 0xf21351619da41a15;
constexpr uint64_t carModels[] = {0x2c2aed8cdc208c27, 0x81c17fd1616d25f4, 0x4c4015feb328af2c, 0x6ca96923a869ba29};
constexpr int rotors = 4, melons = 6, pieces = 1 + rotors + melons, mostCars = 6, toy = 2;
constexpr float room = 0.7f; // that it keeps to everything
constexpr uint32_t itsButtons = button::cross | button::square | button::circle | button::triangle | button::l1 | button::r1 | button::l3 | button::r3 | button::touchpad | button::arrows;

Handle piece[pieces]; // the body, the rotors, and the melons, which are used again and again
bool isBuilt; // the game's own drone did not come, so a case with four discs takes its place

struct Melon {
    bool isFalling;
    int load;
    Vec at, speed;
    uint64_t since;
};
constinit Melon melon[melons] = {};
struct FallingCar {
    Handle car;
    uint64_t since, hitAt; // 0: still falls
};
constinit FallingCar cars[mostCars] = {};
int carCount;

Handle held, grabbed;  // the player or their vehicle, and what hangs under the drone
Vec home, at, speed;
float heading, tilt, spun, behind; // behind: how far the camera stays
bool isUp, isReady, hasLens; // isReady: its buttons were all let go since the menu was open
uint32_t before;
uint64_t dropAt, backUntil, downUntil, holdAt;
int hits;

Carried carried;

bool isNear(const Vec& a, const Now& n, float far) { return (a - n.place).size() < far; }

void order(int upTo = pieces);

void came(Handle h, int tag) {
    if (!h) {
        if (tag == 0 && isUp && !isBuilt) isBuilt = true, report("drone: the game's own did not come: ", maker::lastProblem()), order(1 + rotors);
        return; // it flies without the other parts too
    }
    if (!isUp || exists(piece[tag])) return remove(h);
    piece[tag] = h;
    if (tag == 0) {
        const Vec d = thingOf(h).high() - thingOf(h).low();
        report(isBuilt ? "drone: built, size in cm " : "drone: the game's own, size in cm ", "", static_cast<int64_t>(most(d.x, d.y) * 100));
        behind = isBuilt ? 3.4f : clamp(most(d.x, d.y) * 6, 1.8f, 3.4f);
    }
    native(Fact::Collision, h, false, true, false);
    hold(h, true);
    if (tag > rotors) native(Fact::Visible, h, false);
}

void order(int upTo) {
    for (int i = 0; i < upTo; i++)
        if (!exists(piece[i]) && (isBuilt || i == 0 || i > rotors)) { // the game's own has its rotors
            const uint64_t model = i == 0 ? (isBuilt ? caseModel : droneModel) : i <= rotors ? discModel : melonModel;
            maker::add({.kind = Kind::Object, .model = model, .place = home + Vec{0, 0, 3 + 0.3f * static_cast<float>(i)}, .heading = heading, .tag = i, .done = came});
        }
}

void letGo() {
    if (exists(grabbed)) {
        const bool isSomebody = isPerson(grabbed);
        if (isSomebody) Carried::end(grabbed);
        setVelocity(grabbed, speed);
        if (!isSomebody) native(Fact::SetSpin, grabbed, Vec{});
    }
    grabbed = {};
}

// How many it gets. Only counted, the blow itself is the game's.
int around(const Vec& where, const Now& n) {
    static Near near[24];
    constexpr float far = 9;
    const auto other = [&](Thing t) { return t != n.body && t != n.carThing; };
    return nearest(Kind::Car, where, far, near, size(near), other) + nearest(Kind::Person, where, far, near, size(near), [&](Thing t) { return other(t) && t.isOut(); });
}

void goOff(const Vec& where, int load, const Now& n) {
    static constexpr int kinds[] = {40, 2, 21, 0};
    const int got = load == rockets ? 0 : around(where, n);
    // Near the player it only knocks people over.
    const bool isHarmless = isNear(where, n, 13);
    native(Fact::Explode, where + Vec{0, 0, 0.2f}, isHarmless ? 12 : kinds[load], 0, isHarmless ? 0.1f : 1.0f, true, false, clamp(1 - (where - at).size() / 120, 0, 0.6f));
    if (isHarmless) return say("Drone", "too close to you");
    hits += got;
    if (got > 2 && isRecord(bestDrone, static_cast<float>(got))) celebrate("New record", static_cast<float>(got), " at once");
}

// ---------------------------------------------------------------- what falls
void carCame(Handle h, int) {
    if (!h) return;
    if (!isUp) return remove(h);
    if (carCount == mostCars) remove(cars[0].car), cars[0] = cars[--carCount];
    setPlace(h, at - Vec{0, 0, 3.5f});
    native(Fact::Wake, h);
    setVelocity(h, speed + Vec{0, 0, -8});
    native(Fact::Burn, h, 1.0f, 0, 0);
    cars[carCount++] = {h, nowMs(), 0};
}

void drop(const Now& n) {
    if (n.ms < dropAt) return;
    dropAt = n.ms + (droneDrops == carLoad ? 1200 : 350);
    if (droneDrops == carLoad) {
        if (maker::waiting() < 2) maker::add({.kind = Kind::Car, .model = carModels[static_cast<int>(chance() * 3.99f)], .place = at - Vec{0, 0, 3.5f}, .heading = heading, .done = carCame});
        return;
    }
    for (int i = 0; i < melons; i++)
        if (!melon[i].isFalling) {
            melon[i] = {true, droneDrops, at - Vec{0, 0, 0.5f}, speed, n.ms};
            return;
        }
}

void fall(const Now& n) {
    for (int i = 0; i < melons; i++) {
        Melon& m = melon[i];
        if (!m.isFalling) continue;
        const Handle h = piece[1 + rotors + i];
        m.speed.z -= gravity * n.gameSeconds;
        const Vec to = m.at + m.speed * n.gameSeconds;
        Vec hit = to;
        float water;
        const bool isDown = (to - m.at).size() > 0.001f && lineHits(m.at, to + (to - m.at).unit() * 0.3f, 0x1f, h, hit);
        m.at = isDown ? hit : to;
        if (isDown || (waterAt(to, water) && to.z < water)) m.isFalling = false, goOff(m.at, m.load, n);
        else if (n.ms - m.since > 15000 || !to.isSane()) m.isFalling = false;
        if (!exists(h)) continue;
        native(Fact::Visible, h, m.isFalling);
        setPlace(h, m.at);
        if (m.isFalling && m.load == fire) native(Fact::LightNow, m.at, 255, 120, 30, 9.0f, 14.0f);
    }
    for (int i = 0; i < carCount; i++) {
        FallingCar& c = cars[i];
        const bool isOld = c.hitAt && n.ms - c.hitAt > (isUp ? 8000 : 0);
        if (!exists(c.car) || isOld) {
            remove(c.car), cars[i--] = cars[--carCount];
            continue;
        }
        if (c.hitAt) continue;
        const uint64_t age = n.ms - c.since;
        if (age < 200 || (native<float>(Fact::HeightAbove, c.car, false) > 1.8f && velocityOf(c.car).size() > 4 && age < 8000)) continue;
        c.hitAt = n.ms;
        const Vec where = placeOf(c.car);
        goOff(where, carLoad, n);
        if (!isNear(where, n, 13)) native(Fact::CarExplode, c.car, true, false, Handle{});
    }
}

// A red light where the next one lands.
void mark() {
    float ground;
    if (!surfaceBelow(at - Vec{0, 0, 1}, ground)) return;
    const auto land = [&](float z) {
        const float up = speed.z, high = most(at.z - z, 0.0f), seconds = (up + root(up * up + 2 * gravity * high)) / gravity;
        return Vec{at.x + speed.x * seconds, at.y + speed.y * seconds, z};
    };
    Vec to = land(ground);
    if (surfaceBelow({to.x, to.y, at.z - 1}, ground)) to = land(ground);
    native(Fact::LightNow, to + Vec{0, 0, 0.6f}, 255, 30, 30, 4.0f, 30.0f);
}

// ---------------------------------------------------------------- what hangs under it
void grab(const Now& n) {
    if (grabbed) return letGo(), say("Drone", "let go");
    static Near near[6];
    static constexpr Kind kinds[] = {Kind::Person, Kind::Car};
    float ground = at.z - 12, best = 1000;
    surfaceBelow(at - Vec{0, 0, 1}, ground);
    const Vec under = {at.x, at.y, most(ground + 1, at.z - 12)};
    for (const Kind kind : kinds) {
        const int found = nearest(kind, under, 7, near, size(near), [&](Thing t) { return t != n.body && t != n.carThing && (kind == Kind::Car || t.isOut()); });
        for (int i = 0; i < found; i++) {
            const Thing t = near[i].thing;
            const Handle h = handleOf(t);
            if (kind == Kind::Person && rideOf(h)) continue; // whoever sits in a vehicle comes along with it
            // From its edge, as the middle of a long one can be farther away than somebody beside it.
            const float off = near[i].distance - (kind == Kind::Car ? (t.high().y - t.low().y) / 2 : 0.4f);
            if (off < best) best = off, grabbed = h;
        }
    }
    if (!exists(grabbed)) return grabbed = {}, say("Drone", at.z - ground > 15 ? "fly lower to grab" : "nobody and nothing under it");
    carried = {};
    if (!isPerson(grabbed)) hold(grabbed, false), native(Fact::Wake, grabbed);
    say("Drone", "got it. Square: let go");
}

void carry(const Now& n) {
    if (!grabbed) return;
    if (!exists(grabbed)) return void(grabbed = {});
    const Thing t = thingOf(grabbed);
    const Vec off = at - Vec{0, 0, 1.2f + (t.high().z - t.low().z) / 2} - t.place();
    if (off.size() > 40) return letGo();
    if (isPerson(grabbed)) carried.keep(grabbed, t.place() + off, n.ms);
    const Vec pull = off * 5;
    setVelocity(grabbed, speed + (pull.size() > 22 ? pull.unit() * 22 : pull));
}

// ---------------------------------------------------------------- the drone
void begin(const Now& n) {
    if (n.velocity.size() > 4) return void(drone = 0), say("Drone", "stand still first");
    if (player::isFlying()) return void(drone = 0), say("Drone", "land first");
    player::noClip = 0; // it would follow the same sticks
    world::camera = 0, world::filmEnd();
    isUp = true, isReady = hasLens = isBuilt = false, behind = 3.4f, hits = 0, speed = {}, tilt = -0.15f, heading = n.heading, grabbed = {}, backUntil = downUntil = 0;
    held = n.mover(), hold(held, true);
    home = n.moverThing().place() + Vec{0, 0, 1};
    const Vec above = home + Vec{0, 0, 2.5f};
    Vec hit;
    at = lineHits(home, above, 1, held, hit) ? mix(home, hit, 0.6f) : above;
    pad::keepSticks(true), pad::keepForToy(itsButtons, toy);
    order();
    sayLonger("Drone", "Cross: drop. Square: grab. Circle: back to you");
}

void lens(bool on) {
    constexpr int droneLens = 3;
    if (on == hasLens || (on && world::effect)) return;
    hasLens = on;
    if (on || world::effect == droneLens) world::effect = on ? droneLens : 0, world::effectChanged();
}

// The picture goes back at once. The player is let go when the ground is there again.
void end() {
    if (!isUp) return;
    drone = 0, isUp = false;
    maker::cancel(came), maker::cancel(carCame);
    letGo(), lens(false);
    world::filmEnd();
    pad::keepSticks(false), pad::keepForToy(0, toy);
    for (Handle& p : piece) remove(p), p = {};
    for (Melon& m : melon) m.isFalling = false;
    backUntil = nowMs() + 4000;
}

void setFree() { hold(held, false), held = {}, backUntil = 0; }

void crash(const Vec& where, const Vec& normal, Handle what, const Now& n) {
    if (const Handle car = rideOf(what)) what = car;
    const float hard = speed.size();
    if (droneCrash && hard > 7) {
        letGo();
        goOff(where, bombs, n);
        downUntil = n.ms + 1300, speed = {};
        return;
    }
    if (exists(what) && what != held && hard > 6) {
        if (isPerson(what)) knockOver(what);
        native(Fact::Wake, what), setVelocity(what, velocityOf(what) + speed.unit() * (hard * 0.5f) + Vec{0, 0, 2});
    }
    const float into = speed.dot(normal);
    speed = (speed - normal * (into < 0 ? into * 1.4f : 0)) * 0.7f;
}

void fly(const Now& n) {
    const Sticks s = pad::sticks();
    const bool isFast = (pad::held() & button::l3) && !menu::isOpen();
    heading = turned(heading - s.rightX * 2.2f * n.seconds), tilt = clamp(tilt - s.rightY * 1.6f * n.seconds, -1.5f, 0.6f);
    const float fastest = static_cast<float>(droneSpeed) / 3.6f * (isFast ? 2 : 1);
    Vec want = (ahead(heading) * -s.leftY + beside(heading) * s.leftX) * fastest + Vec{0, 0, (s.r2 - s.l2) * most(fastest * 0.5f, 8.0f)};
    // At the end of its range it only goes back.
    const Vec out = at - home;
    const auto far = static_cast<float>(droneRange);
    if (out.size() > far && want.dot(out) > 0) want = want - out.unit() * want.dot(out.unit()), want = want - out.unit() * 3;
    speed = mix(speed, want, clamp(3.2f * n.seconds, 0, 1));
    const Vec step = speed * n.seconds;
    Vec hit, normal = {0, 0, 1};
    Handle what;
    float water;
    if (speed.size() > 0.05f && lineHits(at, at + step + speed.unit() * room, 0x1f, grabbed ? grabbed : held, hit, &what, &normal)) crash(hit, normal, what, n);
    else at += step;
    if (waterAt(at, water) && at.z < water + room) at.z = water + room, speed.z = most(speed.z, 0.0f);
    native(Fact::LoadAround, at, Vec{});
    showScore("Signal", clamp(100 - 100 * out.size() / far, 0, 100), " %");
    float ground;
    if (surfaceBelow(at, ground)) showScore("Height", most(at.z - ground, 0.0f), " m");
    if (hits) showScore("Hits", static_cast<float>(hits), "");
}

void buttons(const Now& n) {
    const uint32_t down = pad::held() & itsButtons, fresh = down & ~before;
    before = down;
    if (menu::isOpen()) return void(isReady = false);
    if (!down) isReady = true;
    if (!isReady) return;
    if (down & button::cross) drop(n);
    if (fresh & button::square) grab(n);
    if (fresh & button::circle) drone = 0;
}

// Leaning into the way it flies, with the rotors at the corners of the case.
void show(const Now& n) {
    const Vec flat = ahead(heading), side = beside(heading);
    const float nose = clamp(speed.dot(flat) * -0.018f, -0.45f, 0.45f), roll = clamp(speed.dot(side) * 0.018f, -0.45f, 0.45f);
    const Vec forward = flat * cosine(nose) + Vec{0, 0, sine(nose)}, level = Vec{0, 0, cosine(nose)} - flat * sine(nose), up = level * cosine(roll) + side * sine(roll), right = forward.cross(up);
    const auto put = [&](Handle h, const Vec& where, const Vec& along) { setPlace(h, where), turn(h, anglesOf(along, up), {}); };
    float wide = 0.22f, high = 0.08f, disc = 0.14f;
    if (exists(piece[0])) {
        const Thing t = thingOf(piece[0]);
        wide = clamp(most(t.high().x - t.low().x, t.high().y - t.low().y) / 2, 0.1f, 0.6f), high = clamp(t.high().z, 0, 0.4f);
        put(piece[0], at, forward);
    }
    if (exists(piece[1])) disc = clamp(thingOf(piece[1]).high().x, 0.08f, 0.5f);
    spun = turned(spun + n.seconds * 40);
    const Vec turning = forward * cosine(spun) + right * sine(spun);
    for (int i = 0; i < rotors; i++) {
        const float out = wide + disc * 0.6f;
        if (exists(piece[1 + i])) put(piece[1 + i], at + right * (i & 1 ? out : -out) + forward * (i & 2 ? out : -out) + up * high, turning);
    }
    if (n.ms > holdAt) { // what the game lets go is held again
        holdAt = n.ms + 500, hold(held, true);
        for (const Handle& p : piece)
            if (exists(p)) hold(p, true);
    }
    const bool isRed = n.ms / 500 % 2;
    native(Fact::LightNow, at - up * 0.3f, isRed ? 255 : 40, isRed ? 30 : 255, 40, 2.5f, 8.0f);
}

void film() {
    const Vec f = {-sine(heading) * cosine(tilt), cosine(heading) * cosine(tilt), sine(tilt)};
    if (droneView) return world::film(at + ahead(heading) * 0.35f - Vec{0, 0, 0.35f}, at + f * 10, 75);
    Vec eye = at - f * behind + Vec{0, 0, behind * 0.26f}, hit;
    if (lineHits(at, eye, 1, held, hit)) eye = mix(at, hit, 0.85f);
    world::film(eye, at + f * 6, 62);
}

void frame(const Now& n) {
    if (backUntil && !drone) {
        float ground;
        if (n.ms > backUntil || n.isDead || surfaceBelow(home, ground)) setFree();
    }
    if (isUp && (!drone || n.isDead || n.inScene)) {
        const bool isMine = !drone;
        end();
        say("Drone", isMine ? "back in your hands" : "came down");
    }
    if (drone && !isUp) begin(n);
    if (isUp) {
        if (held != n.mover()) hold(held, false), held = n.mover(), hold(held, true); // got in or out
        lens(droneView != 0);
        if (downUntil) {
            if (n.ms > downUntil) downUntil = 0, at = home + Vec{0, 0, 1.5f}, say("Drone", "a new one");
        } else {
            buttons(n), fly(n);
        }
        carry(n), mark(), show(n), film();
    }
    fall(n);
}

bool stop() {
    drone = 0;
    end();
    if (backUntil) setFree();
    for (int left = 4; carCount && left > 0; left--) remove(cars[--carCount].car);
    return carCount == 0;
}

}

const Power dronePower = {"Drone", [] { return drone || isUp || backUntil || carCount; }, frame, stop};

}
