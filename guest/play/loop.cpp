// The looping: small ramps in a ring, each a bit further round and a bit further to the side, so that the way out is
// beside the way in. The vehicle is led along the ring, as one edge after another would throw any of them off.
#include "menu.h"
#include "slab.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::loopSize, toys::loopSpeed = 130, toys::loopLeads = 1, toys::loopFilm;
constexpr const char* const toys::loopSizes[] = {"Big, 20 m high", "Huge, 30 m high", "Insane, 40 m high"};

namespace {

using namespace toys;

constexpr int wide = 2, sides = 26, rows = sides - 1; // the ground is the first side
constexpr float radii[] = {10, 15, 20}, around = 2 * pi;

float radius = 10, heading;
Vec start; // on the ground, in the middle of the way in
int loops;

float shift() { return slab().width * wide + 0.6f; } // from the way in to the way out

// The way through at an angle: 0 is where it begins, pi the top.
struct Spot { Vec at, along, normal; };
Spot spotAt(float angle) {
    const float s = sine(angle), c = cosine(angle);
    const Vec flat = ahead(heading), up = {0, 0, 1};
    return {start + flat * (radius * s) + up * (radius * (1 - c)) + beside(heading) * (shift() * angle / around), flat * c + up * s, up * c - flat * s};
}

Plate plateOf(int i) {
    const Spot spot = spotAt(around * static_cast<float>(i / wide + 1) / sides);
    const float lane = (static_cast<float>(i % wide) - 0.5f * (wide - 1)) * slab().width;
    return {spot.at + beside(heading) * lane - spot.along * (slab().length / 2) - Vec{0, 0, 0.04f}, spot.along, spot.normal};
}

void came(Handle h, int i);
constinit Track track = {"Looping", [] {}, plateOf, came};
void came(Handle h, int i) { track.add(h, i); }

class Ride {
public:
    void frame(const Now& n) {
        if (!track.isReady() || !n.isDriving || n.isDead || (car_ && n.car != car_)) return end();
        if (!isIn_) {
            if (car_ && (n.carThing.place() - leftAt_).size() > 14) end();
            return wait(n);
        }
        loopLeads ? lead(n) : end();
    }
    void end() {
        if (car_) track.passes(car_, false);
        car_ = {}, isIn_ = false;
    }

private:
    void wait(const Now& n) {
        const Vec from = n.carThing.place() - start, flat = ahead(heading);
        const float along = from.dot(flat), side = from.dot(beside(heading)), speed = n.velocity.dot(flat), want = static_cast<float>(loopSpeed) / 3.6f;
        const bool isAtDoor = size(side) < slab().width + 0.4f && size(from.z) < 3 && n.carThing.forward().dot(flat) > 0.75f && speed > 4;
        if (!isAtDoor || along > 2 || along < -30) return;
        if (speed < want) setVelocity(n.car, n.velocity + n.carThing.forward() * least(30 * n.gameSeconds, want - speed));
        if (!loopLeads || along < -most(1.0f, speed * 0.05f)) return;
        track.passes(n.car, true);
        car_ = n.car, isIn_ = true, angle_ = 0, side_ = clamp(side, -slab().width + 1.1f, slab().width - 1.1f), speed_ = most(speed, 12.0f);
        if (loopFilm) world::watch(n.car, start + beside(heading) * (radius * 2.6f) + Vec{0, 0, radius * 0.7f} - flat * (radius * 0.6f), static_cast<uint32_t>(7000 * radius / speed_) + 900);
    }

    void lead(const Now& n) {
        const float under = 0.03f - n.carThing.low().z, inner = radius - under, dt = n.gameSeconds;
        const Vec flat = ahead(heading), place = n.carThing.place(), middle = start + Vec{0, 0, radius};
        // Where it is on the ring. From the vehicle itself, so that no mistake can add up.
        const Vec d = place - middle;
        float now = angleOf(-d.z, d.dot(flat));
        while (now < angle_ - pi) now += around;
        if (now - angle_ > 1.2f || angle_ - now > 0.6f || size(root(d.z * d.z + d.dot(flat) * d.dot(flat)) - inner) > 4) return lost(n);
        angle_ = most(angle_, now);
        const float want = static_cast<float>(loopSpeed) / 3.6f;
        if (speed_ < want) speed_ = least(want, speed_ + 25 * dt);
        if (angle_ > around - 0.03f) return finish(n);
        const Spot spot = spotAt(angle_);
        const Vec right = beside(heading), to = spot.at + spot.normal * under + right * side_, off = to - place;
        const float turning = speed_ / inner;
        setVelocity(n.car, spot.along * speed_ + spot.normal * (off.dot(spot.normal) * 9) + right * (off.dot(right) * 7 + shift() * turning / around));
        const Vec forward = n.carThing.forward(), up = n.carThing.up(), wrong = forward.cross(spot.along) + up.cross(spot.normal);
        native(Fact::SetSpin, n.car, right * turning + wrong * 7);
        showScore("Looping", speed_ * 3.6f, " km/h", true);
    }

    void finish(const Now& n) {
        isIn_ = false, leftAt_ = n.carThing.place(), loops++;
        setVelocity(n.car, ahead(heading) * speed_);
        native(Fact::SetSpin, n.car, Vec{});
        celebrate("Looping", static_cast<float>(loops), loops == 1 ? " done" : " in all");
    }
    void lost(const Now& n) {
        report("looping: it left the way, at degrees ", "", static_cast<int64_t>(angle_ * 57.3f));
        native(Fact::SetSpin, n.car, Vec{});
        end();
    }

    Handle car_ = {};
    bool isIn_ = false;
    float angle_ = 0, side_ = 0, speed_ = 0;
    Vec leftAt_ = {};
};
constinit Ride ride = {};

}

const Power loopPower = {"Looping", [] { return track.isOn(); }, [](const Now& n) { track.frame(n), ride.frame(n); }, [] { return ride.end(), track.clear(); }};

void toys::looping() {
    const Now& n = powers::now();
    if (!track.canBuild()) return;
    ride.end();
    const bool isThere = track.isOn();
    radius = radii[loopSize], heading = n.heading;
    start = n.place + ahead(heading) * (26 + (n.car ? n.velocity.size() : 0) * (isThere ? 1.5f : 3.0f));
    float ground;
    start.z = surfaceBelow(start + Vec{0, 0, 4}, ground) ? ground : n.place.z - 1;
    track.build(rows * wide);
    const Vec low = start + Vec{0, 0, 1.5f}, side = ahead(heading) * radius, top = {0, 0, radius * 2 + 1};
    Vec hit;
    if (lineHits(low, low + top, 1, n.mover(), hit) || lineHits(low, low + side + top * 0.5f, 1, n.mover(), hit)) return say("Looping", "something is in the way here");
    say("Looping", isThere ? "in front of you" : "coming");
}
void toys::loopAway() { ride.end(), track.away(), say("Looping", "gone"); }

}
