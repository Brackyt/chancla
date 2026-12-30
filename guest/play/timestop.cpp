#include "menu.h"
#include "parts.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::timeStop;

namespace {

using namespace toys;

constexpr int most_ = 72;
constexpr float reach = 110;

struct Held {
    Handle who;
    Vec speed, blow; // what it had, and what it was given meanwhile
    bool isCar;
    uint64_t hitAt;
};
constinit Held held[most_] = {};
int count;
PassedOver others = {};
bool isStopped;
uint64_t lookAt;

void stopMore(const Now& n) {
    static Near near[8];
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    for (const Kind kind : kinds) {
        const int found = nearest(kind, n.place, reach, near, size(near), [&](Thing t) {
            if (t == n.body || t == n.carThing || (kind == Kind::Person && !t.isOut())) return false;
            for (int i = 0; i < count; i++)
                if (thingOf(held[i].who) == t) return false;
            return !others.has(t.id(), n.ms);
        });
        for (int i = 0; i < found && count < most_; i++) {
            const Handle h = handleOf(near[i].thing);
            if (!h) continue;
            if (isHeld(h)) { // dominoes, pins, a waiting body: they stand still already, and have to go on doing so
                others.add(near[i].thing.id(), n.ms);
                continue;
            }
            held[count++] = {h, velocityOf(h), {}, kind == Kind::Car, 0};
            setVelocity(h, {});
            hold(h, true);
        }
    }
}

void hit(Held& h, const Vec& blow, uint64_t ms) {
    h.blow += blow;
    h.hitAt = ms;
    float all = 0;
    for (int i = 0; i < count; i++) all += held[i].blow.size();
    isRecord(bestBlast, all);
}

void collect(const Now& n) {
    const float speed = n.velocity.size();
    const Vec me = n.moverThing().place();
    const bool strikes = (pad::held() & button::square) && !n.car, shoots = native<bool>(Fact::IsShooting, n.player);
    Vec aim = {at<float>(live(Fact::CameraAhead)), at<float>(live(Fact::CameraAhead) + 4), at<float>(live(Fact::CameraAhead) + 8)};
    if (aim.size() < 0.9f || aim.size() > 1.1f) aim = ahead(n.heading);
    for (int i = 0; i < count; i++) {
        Held& h = held[i];
        const Thing t = exists(h.who) ? thingOf(h.who) : Thing();
        if (!t) {
            held[i--] = held[--count];
            continue;
        }
        if (h.who == n.car) { // the player sits in it now, and wants to drive
            hold(h.who, false), native(Fact::Wake, h.who);
            held[i--] = held[--count];
            continue;
        }
        const Vec d = t.place() - me;
        const float far = d.size(), room = (n.car ? n.carThing.high().y : 0.8f) + (h.isCar ? 2.6f : 0.8f);
        const bool isFresh = n.ms - h.hitAt > 280;
        if (isFresh && far < room && n.car && speed > 4) hit(h, n.velocity * 0.75f + Vec{0, 0, speed * 0.22f}, n.ms);
        else if (isFresh && far < 3.2f && strikes) hit(h, d.unit() * 7 + Vec{0, 0, 3.5f}, n.ms);
        else if (n.ms - h.hitAt > 90 && shoots && d.dot(aim) > 0 && (d - aim * d.dot(aim)).size() < (h.isCar ? 1.7f : 0.7f)) hit(h, aim * 6 + Vec{0, 0, 2}, n.ms);
        // The more it took, the redder it glows.
        const float charge = h.blow.size();
        if (charge > 1 && far < 60) {
            const float hot = clamp(charge / 60, 0, 1);
            native(Fact::LightNow, t.place() + Vec{0, 0, 1.3f}, 255, static_cast<int>(210 * (1 - hot)), 20, 6.0f, 5 + 14 * hot);
        }
    }
}

// All at once.
void release() {
    float all = 0;
    for (int i = 0; i < count; i++) {
        const Held& h = held[i];
        if (!exists(h.who)) continue;
        hold(h.who, false);
        const float charge = h.blow.size();
        all += charge;
        if (h.isCar) native(Fact::Wake, h.who);
        else if (charge > 1) knockOver(h.who); // people only fly once they fell
        Vec v = h.speed + h.blow;
        if (v.size() > 85) v = v.unit() * 85;
        setVelocity(h.who, v);
        if (h.isCar && charge > 4) native(Fact::SetSpin, h.who, Vec{chance() * 6 - 3, chance() * 6 - 3, chance() * 4 - 2} * clamp(charge / 30, 0.3f, 1.3f));
    }
    count = 0;
    isStopped = false;
    if (all > 5) {
        celebrate("Power released", all, "");
        world::slow(0.35f, 1300);
    }
}

void frame(const Now& n) {
    if (!timeStop || n.isDead || n.inScene) {
        timeStop = 0;
        return release();
    }
    isStopped = true;
    if (n.ms > lookAt) lookAt = n.ms + 60, stopMore(n);
    collect(n);
    float all = 0;
    for (int i = 0; i < count; i++) all += held[i].blow.size();
    showScore("Time stands still", all, "", true);
}

}

const Power timeStopPower = {"Time stop", [] { return timeStop || isStopped; }, frame, [] { return timeStop = 0, release(), true; }};

}
