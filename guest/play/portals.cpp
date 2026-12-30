// Two portals. Whoever goes into one comes out of the other, as fast as before.
#include "aim.h"
#include "make.h"
#include "menu.h"
#include "toys.h"
#include "travel.h"

namespace chancla {

int toys::portalGun, toys::portalSize;
constexpr const char* const toys::portalSizes[] = {"For people", "For vehicles"};

namespace {

using namespace toys;

constexpr uint64_t ball = 0x3cb6dd7df00efd30; // a disco ball: the lights of the portal shine in it
constexpr int balls = 8;
constexpr float radii[] = {1.15f, 3.0f}, tooFar = 170; // from there on the world has to load first
constexpr int colours[][3] = {{255, 60, 170}, {40, 220, 255}};
constexpr const char* names[] = {"Pink portal", "Blue portal"};

struct Portal {
    bool isOpen;
    float radius;
    Vec at, out;   // its middle, and where one comes out
    Vec side, up;  // of the ring
    Made<balls> ring;
    int asked;
};
constinit Portal portals[2] = {};
struct Passed { Handle who; uint64_t until; };
constinit Passed passed[16] = {};
int passedNext, next_;
uint64_t lookAt;
Vec speedAfter; // of the player, behind a trip

void came(Handle h, int which) {
    if (!h) return;
    Portal& p = portals[which];
    if (!p.isOpen || p.ring.count == balls) return remove(h);
    hold(h, true), native(Fact::Collision, h, false, true, false);
    p.ring.add(h);
}

bool isBack(Handle h, uint64_t ms) {
    for (const Passed& o : passed)
        if (o.who == h && ms < o.until) return false;
    return true;
}

// Where the shot or the look meets the world. Nothing there: it stands in front of the player.
void open(int which, const Now& n, const Vec& from, const Vec& way, float reach) {
    Portal& p = portals[which];
    p.radius = radii[portalSize];
    Vec hit, out;
    float ground;
    const bool isThere = lineHits(from, from + way * reach, 1, n.mover(), hit, nullptr, &out);
    if (isThere && !(size(out.size() - 1) < 0.1f)) out = way * -1.0f; // the game did not say how the wall stands
    if (!isThere) hit = n.place + Vec{way.x, way.y, 0}.unit() * 9, out = Vec{-way.x, -way.y, 0}.unit();
    p.out = out.z > 0.6f ? Vec{0, 0, 1} : out.z < -0.6f ? Vec{0, 0, -1} : Vec{out.x, out.y, 0}.unit();
    p.at = hit + p.out * 0.2f;
    if (size(p.out.z) < 0.5f) {
        // On a wall, or free: low enough to walk in, and not in the ground.
        const float lowest = surfaceBelow(p.at + p.out * 0.3f + Vec{0, 0, 1}, ground) ? ground : isThere ? p.at.z - 1 : n.place.z - 1;
        if (!isThere || p.at.z - lowest < 2.6f) p.at.z = lowest + 1.2f;
    }
    p.side = size(p.out.z) > 0.5f ? Vec{1, 0, 0} : Vec{-p.out.y, p.out.x, 0};
    p.up = p.out.cross(p.side);
    p.isOpen = true;
    say(names[which], portals[1 - which].isOpen ? "open, go in" : "open, now the other one");
}

// Along: in front of the portal. Beside: from its middle.
bool isInside(const Portal& p, const Vec& place, const Vec& speed, float reach) {
    const Vec d = place - p.at;
    const float along = d.dot(p.out);
    return along < reach && along > -1.2f && (d - p.out * along).size() < p.radius * 1.1f && speed.dot(p.out) < 0.5f;
}

float reachOf(Thing t, bool isCar) { return isCar ? clamp((t.high().y - t.low().y) / 2, 1, 8) + 0.5f : 1.0f; }

void pass(const Now& n, const Portal& to, Handle h, Thing t, bool isCar, const Vec& speed) {
    const bool isMe = h == n.mover(), isUp = size(to.out.z) > 0.5f;
    const float fast = clamp(speed.size(), isUp ? 7.0f : 2.5f, 90), heading = isUp ? headingOf(t.forward()) : headingOf(to.out);
    const Vec place = to.at + to.out * (reachOf(t, isCar) + 0.6f), out = to.out * fast;
    passed[passedNext] = {h, n.ms + 500}, passedNext = (passedNext + 1) % size(passed);
    if ((to.at - n.place).size() > tooFar) {
        if (!isMe) return;
        speedAfter = out;
        travel::go(names[&to - portals], place, heading, travel::How::Exact, [] { setVelocity(powers::now().mover(), speedAfter); });
        return;
    }
    if (!isCar && !isMe) knockOver(h);
    setPlace(h, place);
    if (isCar) turn(h, {0, 0, heading}, out), native(Fact::Wake, h);
    else native(Fact::SetHeading, h, heading), setVelocity(h, out);
}

void look(const Now& n) {
    for (int i = 0; i < 2; i++) {
        const Portal &in = portals[i], &to = portals[1 - i];
        const Thing me = n.moverThing();
        if (!travel::isBusy() && isBack(n.mover(), n.ms) && isInside(in, me.place(), n.velocity, reachOf(me, static_cast<bool>(n.car)))) return pass(n, to, n.mover(), me, static_cast<bool>(n.car), n.velocity);
        if (n.ms < lookAt) continue;
        static Near near[6];
        static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
        for (const Kind kind : kinds) {
            const bool isCar = kind == Kind::Car;
            const int found = nearest(kind, in.at, in.radius + 7, near, size(near), [&](Thing t) { return t != n.carThing && t != n.body && (isCar || t.isOut()); });
            for (int k = 0; k < found; k++) {
                const Handle h = handleOf(near[k].thing);
                if (!h || !isBack(h, n.ms) || (!isCar && native<Handle>(Fact::CarOf, h, false))) continue;
                const Vec v = velocityOf(h);
                if (isInside(in, near[k].place, v, reachOf(near[k].thing, isCar))) pass(n, to, h, near[k].thing, isCar, v);
            }
        }
    }
    if (n.ms >= lookAt) lookAt = n.ms + 50;
}

void show(const Now& n, int which) {
    Portal& p = portals[which];
    if (!p.isOpen || (p.at - n.place).size() > tooFar) return;
    const int(&c)[3] = colours[which];
    native(Fact::LightNow, p.at + p.out * 0.4f, c[0], c[1], c[2], p.radius * 4, 26.0f);
    if (p.asked < balls && maker::waiting() < 6 && maker::add({.kind = Kind::Object, .model = ball, .place = p.at, .heading = 0, .tag = which, .done = came})) p.asked++;
    const float turnedBy = static_cast<float>(n.ms % 6000) / 6000 * 2 * pi;
    for (int i = 0; i < p.ring.count; i++) {
        const float a = turnedBy + 2 * pi * static_cast<float>(i) / balls;
        if (exists(p.ring.list[i])) setPlace(p.ring.list[i], p.at + (p.side * cosine(a) + p.up * sine(a)) * p.radius);
    }
}

void frame(const Now& n) {
    for (int i = 0; i < 2; i++) show(n, i);
    if (portals[0].isOpen && portals[1].isOpen && !n.isDead && !n.inScene) look(n);
}

bool close() {
    maker::cancel(came), next_ = 0;
    bool isDone = true;
    for (Portal& p : portals) p.isOpen = false, p.asked = 0, isDone = p.ring.clear() && isDone;
    return isDone;
}
bool isThere() { return portals[0].isOpen || portals[1].isOpen || portals[0].ring.count || portals[1].ring.count; }

}

// Without an open one the rest of the rings still goes away, a few in each frame.
const Power portalsPower = {"Portals", isThere, [](const Now& n) { portals[0].isOpen || portals[1].isOpen ? frame(n) : void(close()); }, [] { return portalGun = 0, close(); }};

void toys::portalHere(int which) {
    const Now& n = powers::now();
    const Look look = lookNow(n);
    const float skip = most(0.5f, (n.place - look.eye).dot(look.ahead)); // not what stands between the camera and the player
    open(which, n, look.eye + look.ahead * skip, look.ahead, 90);
}
void toys::portalShot() { portalHere(next_), next_ = 1 - next_; }
void toys::portalsAway() { close(), say("Portals", "gone"); }

}
