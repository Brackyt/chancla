#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::tail;

namespace {

using namespace toys;

constexpr int longest = 24, trail = 1024;
constexpr float step = 0.6f, between = 1.2f, axle = 1.4f; // between two bumpers; from the middle of a vehicle to its axles
constexpr uint64_t joining = 800, falling = 5000;

// The way that was driven, on the road under us. `w` is how far it was from the beginning.
constinit Vec way[trail] = {};
float leaning[trail]; // to the side, at each of these points
int newest, points;

// The first one is right behind us. A new one comes in there, and the others drop back to make room.
struct Wagon {
    Handle car;
    float behind;       // us, along the way
    Vec from, fromTurn; // where it was when it joined
    uint64_t joinedAt;
};
constinit Wagon wagon[longest] = {};
int count;
Handle engine;
uint64_t lostAt;
bool isFlying;

const Vec& point(int back) { return way[(newest - back + 2 * trail) % trail]; }

// Nothing that happens on the way may break them.
void protect(Handle h, bool on) {
    native(Fact::SetInvincible, h, on), native(Fact::CarDents, h, !on), native(Fact::CarBreak, h, !on), native(Fact::CarTyresBurst, h, !on);
}

void letGo() {
    for (int i = 0; i < count; i++)
        if (exists(wagon[i].car)) protect(wagon[i].car, false), native(Fact::PassEnd, wagon[i].car);
    if (engine && exists(engine)) native(Fact::PassEnd, engine);
    count = points = 0, engine = {}, isFlying = false;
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
        for (int k = 0; k < count; k++)
            if (exists(wagon[k].car)) native(Fact::PassThrough, wagon[k].car, h, false); // the way may cross itself
        for (int k = count; k > 0; k--) wagon[k] = wagon[k - 1];
        wagon[0] = {h, between - n.carThing.low().y + close[i].thing.high().y, close[i].place, native<Vec>(Fact::Rotation, h, 2), n.ms}, count++;
        isRecord(bestTail, static_cast<float>(count));
        say("Snake", count, " cars");
    }
}

// Where the way was at a distance behind us. The answers are asked for from the front to the back, so it goes on from the last one.
class Way {
public:
    Way(const Vec& now, float lean, const Vec& forward) : now_(now), forward_(forward), lean_(lean), head_(point(0).w + (now - point(0)).size()) {}

    Vec at(float behind, float* lean = nullptr) {
        const float want = head_ - behind;
        if (want >= point(0).w) return between_(now_, lean_, head_, 0, want, lean);
        if (point(k_).w < want) k_ = 0;
        while (k_ + 1 < points && point(k_ + 1).w > want) k_++;
        if (k_ + 1 < points) return between_(point(k_), leanAt(k_), point(k_).w, k_ + 1, want, lean);
        // Before the beginning: straight on.
        const Vec last = point(points - 1), d = points > 1 ? point(points - 2) - last : forward_;
        if (lean) *lean = 0;
        return last - (d.size() > 0.1f ? d.unit() : forward_) * (last.w - want);
    }

private:
    static float leanAt(int back) { return leaning[(newest - back + 2 * trail) % trail]; }
    static Vec between_(const Vec& a, float leanA, float alongA, int k, float want, float* lean) {
        const Vec& b = point(k);
        const float part = alongA - b.w > 0.001f ? (alongA - want) / (alongA - b.w) : 0;
        if (lean) *lean = mix(leanA, leanAt(k), part);
        return mix(a, b, part);
    }
    Vec now_, forward_;
    float lean_, head_;
    int k_ = 0;
};

// Going back takes the way up again, so that the tail backs up on it too.
void remember(const Vec& at, float lean, bool isBack, const Vec& forward) {
    if (isBack) {
        while (points > 2 && (point(0) - at).dot(forward) > 0) newest = (newest - 1 + trail) % trail, points--;
        return;
    }
    const float far = points ? (at - point(0)).size() : 0;
    if (points && far < step) return;
    const float along = points ? point(0).w + far : 0;
    newest = (newest + 1) % trail, points = least(points + 1, trail);
    way[newest] = at, way[newest].w = along, leaning[newest] = lean;
    if (along < 8192) return;
    for (Vec& p : way) p.w -= 4096; // small numbers are finer
}

// It is still a real vehicle that bumps into others. It gets the speed that keeps it on the way, and is turned along it.
void lead(const Now& n, Wagon& w, const Thing& t, Way& path, float speed) {
    float lean;
    const Vec front = path.at(w.behind - axle), road = path.at(w.behind, &lean), back = path.at(w.behind + axle), along = front - back;
    const Vec to_ = along.size() > 0.5f ? along.unit() : n.carThing.forward();
    const Vec angles = {angleOf(to_.flat(), to_.z), lean, headingOf(to_)};
    const Vec flat = ahead(angles.z);
    Vec to = road + Vec{-flat.x * to_.z, -flat.y * to_.z, to_.flat()} * -t.low().z;
    const float part = ease(static_cast<float>(n.ms - w.joinedAt) / static_cast<float>(joining));
    const Vec now = native<Vec>(Fact::Rotation, w.car, 2);
    if (part < 1) { // on its way into the tail
        to = mix(w.from, to, part);
        setPlace(w.car, to);
        const auto towards = [&](float a, float b) { return a + turned(b - a) * part; };
        return turn(w.car, {towards(w.fromTurn.x, angles.x), towards(w.fromTurn.y, angles.y), towards(w.fromTurn.z, angles.z)}, to_ * speed);
    }
    const Vec off = to - t.place();
    if (off.size() > 1) setPlace(w.car, to);
    const Vec v = to_ * speed + (off.size() > 1 ? Vec{} : off * 8);
    const float wrong = most(size(turned(angles.z - now.z)), most(size(turned(angles.x - now.x)), size(turned(angles.y - now.y))));
    wrong > 0.015f ? turn(w.car, angles, v) : setVelocity(w.car, v);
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
    if (points && (at - point(0)).size() > 40) letGo(), engine = n.car; // travelled
    const float speed = n.velocity.dot(forward), lean = clamp(native<Vec>(Fact::Rotation, n.car, 2).y, -0.45f, 0.45f);
    remember(at, lean, speed < -0.5f, forward);
    join(n);
    if (n.gameSeconds <= 0) return;

    Way path(at, lean, forward);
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
        lead(n, w, t, path, pace - moved / n.gameSeconds);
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
