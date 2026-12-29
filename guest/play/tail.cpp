#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::tail;

namespace {

using namespace toys;

constexpr int longest = 24, trail = 1024;
constexpr float step = 0.6f, gap = 7.2f;

// The way that was driven, one point every 60 cm. Each vehicle of the tail has its place on it.
struct Point { float x, y, z, heading; };
constinit Point way[trail] = {};
int newest, points;
constinit Handle wagon[longest] = {};
constinit uint64_t joinedAt[longest] = {};
int count;
Handle engine;
uint64_t lostAt;

const Point& pointBehind(float distance) { return way[(newest - least(static_cast<int>(distance / step), points - 1) + 2 * trail) % trail]; }

void forget() { count = points = 0, engine = {}; }

// Everybody goes up in the air.
void burst(const Now& n) {
    for (int i = 0; i < count; i++) {
        if (!exists(wagon[i])) continue;
        const float a = static_cast<float>(i) * 0.9f;
        setVelocity(wagon[i], {cosine(a) * 9, sine(a) * 9, 13 + chance() * 6});
        native(Fact::SetSpin, wagon[i], Vec{chance() * 5 - 2.5f, chance() * 5 - 2.5f, 0});
    }
    celebrate("Snake", static_cast<float>(count), " cars");
    lostAt = n.ms;
    forget();
}

void join(const Now& n) {
    if (count == longest || n.velocity.size() < 2 || n.ms - lostAt < 2500) return;
    static Near close[4];
    const Vec size_ = n.carThing.high();
    const int found = nearest(Kind::Car, n.carThing.world({0, size_.y * 0.6f, 0}), size_.y + 3.4f, close, size(close), [&](Thing t) { return t != n.carThing && t.isStreet(); });
    for (int i = 0; i < found && count < longest; i++) {
        const Handle h = handleOf(close[i].thing);
        bool isIn = false;
        for (int k = 0; k < count; k++) isIn = isIn || wagon[k] == h;
        if (isIn || !h) continue;
        keep(h);
        native(Fact::Wake, h);
        native(Fact::PassThrough, n.car, h, false);
        wagon[count] = h, joinedAt[count] = n.ms, count++;
        isRecord(bestTail, static_cast<float>(count));
        say("Snake", count, " cars");
    }
}

bool isOn() { return tail || count; }

void frame(const Now& n) {
    if (!tail || !n.car || (engine && engine != n.car)) {
        if (engine && exists(engine)) native(Fact::PassEnd, engine);
        return forget();
    }
    engine = n.car;
    const Vec at = n.carThing.place();
    const Point& last = way[newest];
    if (!points || (Vec{last.x, last.y, last.z} - at).size() >= step) {
        if (points && (Vec{last.x, last.y, last.z} - at).size() > 40) forget(), engine = n.car;
        newest = (newest + 1) % trail, points = least(points + 1, trail);
        way[newest] = {at.x, at.y, at.z, n.heading};
    }
    join(n);
    for (int i = 0; i < count; i++) {
        const Thing t = exists(wagon[i]) ? thingOf(wagon[i]) : Thing();
        if (!t) {
            for (int k = i + 1; k < count; k++) wagon[k - 1] = wagon[k], joinedAt[k - 1] = joinedAt[k];
            count--, i--;
            continue;
        }
        const Point& to = pointBehind(gap * static_cast<float>(i + 1));
        const Vec from = t.place(), d = Vec{to.x, to.y, to.z} - from;
        const float far = d.size();
        // It is driven by its speed, so it still bumps and jumps like a real one.
        Vec v = d * 5.5f;
        const float most_ = n.velocity.size() * 1.6f + 14;
        if (v.size() > most_) v = v.unit() * most_;
        const Vec now = velocityOf(wagon[i]);
        setVelocity(wagon[i], {mix(now.x, v.x, 0.35f), mix(now.y, v.y, 0.35f), far > 3 ? mix(now.z, v.z, 0.3f) : now.z});
        const float heading = headingOf(t.forward()), off = turned(to.heading - heading);
        if (far < 14 && size(off) > 0.03f) native(Fact::SetHeading, wagon[i], heading + clamp(off, -2.6f * n.seconds, 2.6f * n.seconds));
        // Bite your own tail and it is over. The first ones are always close, so they do not count.
        const bool isOld = n.ms - joinedAt[i] > 3000;
        if (i >= 4 && isOld && far < 3 && (from - n.carThing.world({0, n.carThing.high().y, 0})).size() < 2.6f) return burst(n);
    }
    showScore("Snake", static_cast<float>(count), "");
    if (recordOf(bestTail) > 0) showScore("Longest", recordOf(bestTail), "");
}

}

const Power tailPower = {"Snake", isOn, frame, [] {
                             tail = 0;
                             if (engine && exists(engine)) native(Fact::PassEnd, engine);
                             return forget(), true;
                         }};

}
