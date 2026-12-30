// What no human can do: through walls, through the air, up a wall, and blows that send people flying.
//
// In the air the animation decides how fast somebody moves, so the place is ours in every frame, and the speed is only told
// to the game so that it does not pull at the body meanwhile.
#include "aim.h"
#include "menu.h"
#include "parts.h"
#include "player.h"
#include "travel.h"

namespace chancla {

int player::noClip, player::clipSpeed = 30, player::flight, player::flightSpeed = 40, player::flightPose, player::jetpack, player::glide, player::wallRun, player::punch, player::heat;
constexpr const char* const player::poseNames[] = {"Falling", "Skydiver"};

namespace {

using namespace player;

constexpr float standing = 1.0f; // the middle of the body above the ground
constexpr int toy = 1;

Vec upOnly(float z) { return {0, 0, z}; }

// ---------------------------------------------------------------- through everything
class Clip {
public:
    void frame(const Now& n) {
        if (!noClip || n.isDead || n.inScene) return end();
        if (held_ != n.mover()) { // got in or out
            end();
            held_ = n.mover(), at_ = placeOf(held_), hold(held_, true);
            say("No clip", "R2 up, L2 down, L3 faster");
        }
        pad::keepForToy(button::l2 | button::r2, toy);
        // Somebody else put the player elsewhere: a trip, a moment, a rewind.
        const Vec real = placeOf(held_);
        const bool isMoved = (real - at_).size() > 0.5f;
        if (isMoved) at_ = real;
        if (travel::isBusy() || isMoved) return;
        if (n.ms > holdAt_) holdAt_ = n.ms + 500, hold(held_, true);
        const Look look = lookNow(n);
        const Sticks s = pad::sticks();
        const float speed = static_cast<float>(clipSpeed) * (pad::held() & button::l3 ? 4 : 1), heading = headingOf(look.ahead);
        at_ += (look.ahead * -s.leftY + beside(heading) * s.leftX + upOnly(s.r2 - s.l2)) * (speed * n.seconds);
        if (!at_.isSane()) at_ = placeOf(held_);
        setPlace(held_, at_);
        if (n.car) turn(held_, {0, 0, heading}, {});
        else native(Fact::SetHeading, held_, heading), setVelocity(held_, {});
    }
    void end() {
        if (!held_) return;
        pad::keepForToy(0, toy);
        if (exists(held_)) hold(held_, false), setVelocity(held_, {});
        held_ = {};
    }
    bool isOn() const { return static_cast<bool>(held_); }

private:
    Handle held_ = {};
    Vec at_;
    uint64_t holdAt_ = 0;
};
constinit Clip clip = {};

// ---------------------------------------------------------------- through the air
class Air {
public:
    enum Mode { Ground, Fly, Jet, Wing, Wall, Over, Fall }; // Over: up on the edge of a wall. Fall: down again, without harm

    void frame(const Now& n) {
        const bool canUse = !n.car && !n.isDead && !n.inScene && !clip.isOn() && !native<bool>(Fact::IsSwimming, n.player);
        if (!canUse) return end(n);
        const float height = native<float>(Fact::HeightAbove, n.player, false);
        const uint32_t held = pad::held() & ~pad::kept();
        const bool up = (held & button::cross) != 0, isLow = height < standing + 0.3f;
        if (!up) upSince_ = 0;
        else if (!upSince_) upSince_ = n.ms;
        const Look look = lookNow(n);
        const Vec wanted = decide(n, look, height, up, isLow);
        if (mode_ == Ground) return;
        const float sharp = mode_ == Wing ? 1.6f : mode_ == Wall ? 14 : 6;
        v_ = mode_ == Fall ? v_ + upOnly(-gravity * n.gameSeconds) : mix(v_, wanted, clamp(sharp * n.gameSeconds, 0, 1));
        if (v_.size() > 125) v_ = v_.unit() * 125;
        move(n);
        if (isLow && v_.z <= 0.2f && n.ms - since_ > 400) land(n);
    }
    void end(const Now& n) {
        if (mode_ != Ground) land(n);
    }
    bool isOn() const { return mode_ != Ground; }
    // Down from here, without harm.
    void fall(const Now& n) { start(n, Fall), v_ = {}; }

private:
    void start(const Now& n, Mode mode) {
        if (mode_ == mode) return;
        if (mode_ == Ground) at_ = placeOf(n.player), v_ = n.velocity, since_ = n.ms, body_ = n.player;
        if (mode == Fly) pad::keepForToy(button::r2, toy), poses(n);
        else if (mode_ == Fly) pad::keepForToy(0, toy);
        mode_ = mode, modeSince_ = n.ms;
    }
    void poses(const Now& n) {
        if (flightPose && known(Fact::SkyDive)) native(Fact::SkyDive, n.player, true), isPosing_ = true;
    }
    void land(const Now& n) {
        pad::keepForToy(0, toy);
        if (exists(body_)) {
            setVelocity(body_, {v_.x * 0.3f, v_.y * 0.3f, 0});
            if (isPosing_ && body_ == n.player) native(Fact::TasksStop, body_, 0, 0, 1, 1, 0);
        }
        isPosing_ = false, mode_ = Ground, v_ = {};
    }

    // What the player does now, and how fast that should go.
    Vec decide(const Now& n, const Look& look, float height, bool up, bool isLow) {
        const Sticks s = pad::sticks();
        const float heading = headingOf(look.ahead);
        const Vec flat = ahead(heading), stick = flat * -s.leftY + beside(heading) * s.leftX;
        const bool isHigh = height > 3.5f;
        if (mode_ == Fly && !flight) start(n, Fall);
        if (flight && (mode_ == Fly || (up && n.ms - upSince_ > 350) || (isHigh && mode_ != Ground))) {
            start(n, Fly);
            const float speed = static_cast<float>(flightSpeed) * (1 + 2 * s.r2);
            native(Fact::SetHeading, n.player, heading);
            showScore("Speed", v_.size() * 3.6f, " km/h");
            return (look.ahead * -s.leftY + beside(heading) * s.leftX) * speed + upOnly((up ? 12.0f : 0) - (pad::held() & button::circle ? 12.0f : 0));
        }
        if (mode_ == Over && n.ms - modeSince_ < 350) return flat * 5 + upOnly(4);
        if (wallRun && (mode_ == Wall || !isLow || up) && -s.leftY > 0.4f && hasWall(n, flat)) return start(n, Wall), upOnly(8);
        if (mode_ == Wall && -s.leftY > 0.4f) return start(n, Over), flat * 5 + upOnly(5);
        if (jetpack && ((up && n.ms - upSince_ > 200) || (mode_ == Jet && !isLow))) {
            start(n, Jet);
            const Vec feet = n.place - upOnly(0.9f);
            if (up) native(Fact::LightNow, feet, 255, 140, 40, 7.0f, 14.0f);
            showScore("Height", most(height - standing, 0.0f), " m");
            return stick * 16 + upOnly(up ? 13.0f : -5.0f);
        }
        if (glide && (mode_ == Wing || (isHigh && n.velocity.z < -5) || (mode_ == Fall && isHigh)) && !isLow) {
            start(n, Wing);
            // Looking down makes it faster, looking up slower, and nobody climbs for long.
            const float down = clamp(-look.ahead.z, -0.35f, 0.9f), fast = 24 + 45 * most(down, 0.0f);
            native(Fact::SetHeading, n.player, heading);
            showScore("Speed", v_.size() * 3.6f, " km/h");
            showScore("Height", most(height - standing, 0.0f), " m");
            return flat * fast + upOnly(-3.5f - 22 * most(down, 0.0f) + (down < 0 ? 12 * -down * clamp(v_.flat() / 40, 0, 1) : 0));
        }
        if (mode_ != Ground) start(n, Fall);
        return {};
    }
    static bool hasWall(const Now& n, const Vec& flat) {
        Vec hit;
        const Vec from = placeOf(n.player);
        return lineHits(from, from + flat * 1.1f, 0x13, n.player, hit);
    }

    void move(const Now& n) {
        const Vec real = placeOf(n.player);
        if ((real - at_).size() > 3 + v_.size() * n.gameSeconds * 3) at_ = real; // the game had a reason
        const Vec step = v_ * n.gameSeconds;
        if (step.size() < 0.0001f) return void(setPlace(n.player, at_));
        const Vec way = step.unit();
        const float body = way.z > 0.5f ? 1.0f : way.z < -0.5f ? 0.95f : 0.55f;
        Vec hit;
        if (lineHits(at_, at_ + step + way * body, 0x13, n.player, hit)) {
            // Not through it. Along it, if that goes.
            const Vec rise = upOnly(step.z);
            v_ = {v_.x * 0.2f, v_.y * 0.2f, v_.z};
            if (lineHits(at_, at_ + rise + upOnly(step.z > 0 ? 1.0f : -0.95f), 0x13, n.player, hit)) v_.z = 0;
            else at_ += rise;
        } else {
            at_ += step;
        }
        setPlace(n.player, at_);
        setVelocity(n.player, v_);
    }

    Mode mode_ = Ground;
    Handle body_ = {};
    Vec at_, v_;
    uint64_t since_ = 0, modeSince_ = 0, upSince_ = 0;
    bool isPosing_ = false;
};
constinit Air air = {};

// ---------------------------------------------------------------- blows
void fling(Handle who, bool isPerson, const Vec& speed) {
    if (isPerson) knockOver(who);
    native(Fact::Wake, who);
    setVelocity(who, speed);
}

// Whoever stands close to the player and loses health was hit by them.
class Fist {
public:
    void frame(const Now& n) {
        if (!punch || n.car || n.isDead) return void(count_ = 0);
        for (int i = 0; i < flyingCount_; i++) { // somebody who was still on their feet did not go
            if (n.ms - flying_[i].since < 60) continue;
            if (exists(flying_[i].who)) setVelocity(flying_[i].who, flying_[i].v);
            flying_[i--] = flying_[--flyingCount_];
        }
        static Near near[most_];
        One now[most_];
        const int found = nearest(Kind::Person, n.place, 3, near, most_, [&](Thing t) { return t != n.body && t.isOut(); });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(near[i].thing);
            now[i] = {h, native<int>(Fact::Health, h)};
            for (int k = 0; k < count_; k++) {
                if (one_[k].who != h || now[i].health >= one_[k].health) continue;
                Vec away = near[i].place - n.place;
                away.z = 0;
                const float speed = static_cast<float>(punch);
                const Vec v = away.unit() * speed + upOnly(3 + speed * 0.3f);
                fling(h, true, v);
                if (flyingCount_ < most_) flying_[flyingCount_++] = {h, v, n.ms};
                native(Fact::CamShake, joaat("hand_shake"), 0.8f);
            }
        }
        for (int i = 0; i < found; i++) one_[i] = now[i];
        count_ = found;
    }

private:
    static constexpr int most_ = 6;
    struct One { Handle who; int health; };
    struct Gone { Handle who; Vec v; uint64_t since; };
    One one_[most_] = {};
    Gone flying_[most_] = {};
    int count_ = 0, flyingCount_ = 0;
};
constinit Fist fist = {};

uint64_t burnAt;
void eyes(const Now& n) {
    if (!heat || n.car || n.isDead || !(pad::held() & button::l2)) return;
    const Look look = lookNow(n);
    Handle what = lookedAt(n, Kind::Person, 90);
    if (!what) what = lookedAt(n, Kind::Car, 90);
    Vec to = look.eye + look.ahead * 95;
    const bool isWorld = !what && lineHits(look.eye, to, 1, n.player, to);
    if (what) to = placeOf(what);
    const Vec from = n.place + upOnly(0.65f);
    const float far = (to - from).size();
    for (int i = 1; i <= 5; i++) native(Fact::LightNow, mix(from, to, static_cast<float>(i) / 5), 255, 20, 10, i == 5 ? 6.0f : 1.6f, 20.0f);
    if (n.ms < burnAt || far < 3) return;
    burnAt = n.ms + 280;
    if (what) native(Fact::Burn, what, 1.0f, 0, 0);
    else if (isWorld) native(Fact::Explode, to, 2, 0, 0.3f, false, false, 0.0f);
}

bool isOn() { return noClip || clip.isOn() || flight || jetpack || glide || wallRun || air.isOn() || punch || heat; }

constexpr float high = 3;
bool isHighUp(const Now& n) { return !n.car && !n.isDead && native<float>(Fact::HeightAbove, n.player, false) > high; }

void frame(const Now& n) {
    const bool wasClip = clip.isOn();
    clip.frame(n);
    if (wasClip && !clip.isOn() && !n.inScene && isHighUp(n)) air.fall(n);
    if (flight || jetpack || glide || wallRun || air.isOn()) air.frame(n);
    fist.frame(n);
    eyes(n);
}

bool stop() {
    const bool wasUp = (clip.isOn() || air.isOn()) && powers::hasBody() && isHighUp(powers::now());
    noClip = flight = jetpack = glide = wallRun = punch = heat = 0;
    clip.end(), air.end(powers::now());
    // Nobody is left to catch them, so they are put down.
    const Vec p = powers::now().place;
    float ground;
    if (wasUp && surfaceBelow(p, ground)) setPlace(powers::now().player, {p.x, p.y, ground + standing}), setVelocity(powers::now().player, {});
    return true;
}

}

const Power heroPower = {"Superpowers", isOn, frame, stop};

bool player::isFlying() { return air.isOn() || (clip.isOn() && !powers::now().car); }

void player::shout() {
    const Now& n = powers::now();
    constexpr float reach = 38;
    const Vec way = lookNow(n).ahead, flat = Vec{way.x, way.y, 0}.unit();
    static Near near[16];
    int hit = 0;
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    for (const Kind kind : kinds) {
        const int found = nearest(kind, n.place, reach, near, size(near), [&](Thing t) { return t != n.body && t != n.carThing && (kind == Kind::Car || t.isOut()); });
        for (int i = 0; i < found; i++) {
            const Vec d = near[i].place - n.place;
            if (d.unit().dot(flat) < 0.6f) continue;
            const float strong = 1 - 0.6f * near[i].distance / reach;
            fling(handleOf(near[i].thing), kind == Kind::Person, (d.unit() * 0.4f + flat * 0.6f) * (38 * strong) + upOnly(13 * strong));
            hit++;
        }
    }
    native(Fact::CamShake, joaat("hand_shake"), 2.0f);
    say("Shout", hit, hit == 1 ? " flies" : " fly");
}

}
