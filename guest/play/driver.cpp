#include "cars.h"
#include "menu.h"
#include "parts.h"
#include "player.h"
#include "toys.h"

namespace chancla {

int cars::safe, cars::clean, cars::fuel, cars::tyres, cars::topSpeed, cars::enginePower = 100, cars::grip = 100, cars::drift, cars::brakes = 100, cars::hop, cars::boost, cars::onWater, cars::underWater,
    cars::glue, cars::pull, cars::rainbow, cars::rainbowPace = 1, cars::glow, cars::autopilot;
constexpr const char* const cars::underNames[] = {"Off", "On the sea floor", "Like a submarine"};
constexpr const char* const cars::autopilotNames[] = {"Calm", "In a hurry", "Flat out"};
constexpr const char* const cars::paceNames[] = {"Slow", "Medium", "Fast"};
constexpr const char* const cars::pullNames[] = {"Earth", "Moon", "Mars", "Feather", "Heavy"};

namespace {

using namespace cars;

// Numbers in the game's description of how a vehicle drives. All of one model may share them, so the old ones come back
// as soon as the player leaves it. When the game writes one again itself, that is the new normal one.
class Handling {
public:
    void frame(Handle car) {
        const Thing t = thingOf(car);
        const uint32_t id = t ? t.id() : 0;
        if (id != id_) restore(), id_ = id, find(t);
        for (int i = 0; i < count_; i++) {
            Value& v = value_[i];
            const float now = at<float>(v.place);
            if (now != v.written) v.normal = now;
            const float want = v.normal * factor(v.what);
            if (want != now) putAt(v.place, want);
            v.written = want;
        }
    }
    void restore() {
        for (int i = 0; i < count_; i++)
            if (at<float>(value_[i].place) == value_[i].written) putAt(value_[i].place, value_[i].normal);
        count_ = 0, id_ = 0;
    }
    static bool isWanted() { return enginePower != 100 || grip != 100 || drift || brakes != 100; }

private:
    enum What : uint8_t { Power, Brake, Handbrake, Grip, SlideGrip };
    struct Value {
        uint64_t place;
        float normal, written;
        What what;
    };

    static float factor(What w) {
        const float g = static_cast<float>(grip) / 100;
        switch (w) {
        case Power: return static_cast<float>(enginePower) / 100;
        case Brake: case Handbrake: return static_cast<float>(brakes) / 100;
        case Grip: return g * (drift ? 0.6f : 1);
        case SlideGrip: return g * (drift ? 0.4f : 1);
        }
        return 1;
    }
    void add(uint64_t place, What what) {
        const float now = at<float>(place);
        if (count_ < size(value_) && now > 0.0001f && now < 100000) value_[count_++] = {place, now, now, what};
    }
    void find(Thing car) {
        if (!car || !known(Fact::Handling)) return;
        const uint64_t h = routine<uint64_t(uint32_t)>(Fact::Handling)(car.id());
        if (!isPointer(h)) return;
        const uint32_t sections = at<uint32_t>(h + 0x24);
        const uint64_t list = at<uint64_t>(h + 0x28);
        if (sections > 64 || !isPointer(list)) return;
        for (uint32_t i = 0; i < sections; i++) {
            const uint64_t s = at<uint64_t>(list + 8ull * i);
            if (!isPointer(s)) continue;
            const uint64_t kind = at<uint64_t>(s);
            if (kind == live(Fact::EngineSection)) add(s + 0x20, Power);
            if (kind != live(Fact::WheelSection)) continue;
            add(s + 0xb4, Brake), add(s + 0xcc, Handbrake);
            const uint64_t axles = at<uint64_t>(s + 0x1f8);
            const uint16_t n = at<uint16_t>(s + 0x200);
            for (uint64_t a = 0; isPointer(axles) && a < n && a < 4; a++) add(axles + 0x34 * a + 0x24, Grip), add(axles + 0x34 * a + 0x28, SlideGrip);
        }
    }

    Value value_[16];
    int count_ = 0;
    uint32_t id_ = 0;
};
constinit Handling handling = {};

Handle last;
bool wasSafe, hadSpeed, wasTyres;
uint64_t again, hopAt, rainbowAt;
int rainbowStep, autopilotNow;
bool wasL3;

bool isOn() {
    return safe || clean || fuel || tyres || topSpeed || hop || boost || onWater || underWater || glue || pull || rainbow || glow || autopilotNow || Handling::isWanted();
}

void giveBack(Handle car) {
    if (!exists(car)) return;
    if (wasSafe) native(Fact::SetInvincible, car, false), native(Fact::CarDents, car, true), native(Fact::CarBreak, car, true);
    if (hadSpeed) native(Fact::CarTopSpeed, car, 0.0f);
    if (wasTyres) native(Fact::CarTyresBurst, car, true);
    wasSafe = hadSpeed = wasTyres = false;
}

void repeatNow(Handle car) {
    if (safe) native(Fact::SetInvincible, car, true), native(Fact::CarDents, car, false), native(Fact::CarBreak, car, false), wasSafe = true;
    if (tyres || safe) native(Fact::CarTyresBurst, car, false), wasTyres = true;
    if (clean) native(Fact::CarWash, car), native(Fact::CarDirt, car, 0.0f);
    if (fuel) native(Fact::CarFuel, car, 1.0f);
    if (topSpeed) native(Fact::CarTopSpeed, car, static_cast<float>(topSpeed)), hadSpeed = true;
}

// The sea as a road. Wheels find nothing to grip on water, so what they would do is done here: gas, brakes, steering, and
// staying level. The height is the one of the water without its small waves.
class Sea {
public:
    // Changes `v`, and says whether the vehicle is on water.
    bool drive(const Now& n, Vec& v, float height) {
        constexpr int boat = 9;
        const Thing& t = n.carThing;
        const Vec at = t.place();
        const float under = -t.low().z; // from the middle of the vehicle down to its wheels
        float water;
        const bool isOver = t.carType() != boat && waterAt(at, water) && at.z < water + under + 1.0f;
        if (!isOver || height < under + 0.35f) { // on land, in the air, or on the ground where the water is shallow
            if (isOn_ && exists(n.car)) native(Fact::SetSpin, n.car, Vec{});
            return isOn_ = false;
        }
        const float dt = n.gameSeconds;
        if (!isOn_) isOn_ = true, level_ = water, engineAt_ = 0;
        level_ = mix(level_, water, clamp(dt * 2.5f, 0, 1));
        if (n.ms >= engineAt_) engineAt_ = n.ms + 1000, native(Fact::CarEngine, n.car, true, true, false);
        const float off = level_ + under + 0.12f - at.z;
        v.z = off > -0.4f ? clamp(6 * off, -3, 7) : v.z; // higher up it simply falls

        const Sticks s = pad::sticks();
        Vec forward = t.forward();
        forward.z = 0, forward = forward.unit();
        const Vec right = {forward.y, -forward.x, 0};
        float speed = v.dot(forward);
        const float side = v.dot(right) * (1 - clamp(3.5f * dt, 0, 1)), gas = s.r2 - s.l2;
        const float fastest = gas > 0 ? 60 : 14;
        if (size(gas) < 0.05f) speed *= 1 - clamp(0.35f * dt, 0, 1);
        else if (gas * speed < 0) speed += 24 * gas * dt; // brakes
        else if (size(speed) < fastest) speed += (gas > 0 ? 15 : 9) * (1 - size(speed) / fastest) * gas * dt;
        v.x = forward.x * speed + right.x * side, v.y = forward.y * speed + right.y * side;

        const float grip = clamp(speed / 7, -1, 1) / (1 + size(speed) / 45), wheel = size(s.leftX) > 0.12f ? s.leftX : 0;
        const Vec up = t.up();
        native(Fact::SetSpin, n.car, Vec{5 * up.y, -5 * up.x, -1.7f * wheel * grip});
        return true;
    }
    void forget() { isOn_ = false; }

private:
    bool isOn_ = false;
    float level_ = 0;
    uint64_t engineAt_ = 0;
};
constinit Sea sea = {};

// Below the water. The wheels find little to hold on to down there, and the engine would drown, so this is what they would do.
class Dive {
public:
    bool drive(const Now& n, Vec& v, float height) {
        const Thing& t = n.carThing;
        const Vec at = t.place();
        const float under = -t.low().z, dt = n.gameSeconds;
        float water;
        const bool isDeep = waterAt(at, water) && at.z + t.high().z < water + (isOn_ ? 0.6f : -0.2f);
        if (!isDeep) return end(n.car), false;
        if (!isOn_) isOn_ = true, next_ = 0, say("Under water", underWater == 2 ? "left stick: up and down too" : "drive on");
        if (n.ms >= next_) {
            next_ = n.ms + 500;
            native(Fact::CarMotor, n.car, 1000.0f), native(Fact::CarEngine, n.car, true, true, false);
            native(Fact::Breath, n.player, 100000.0f), native(Fact::PersonFlag, n.player, 211, false), native(Fact::StaySeated, n.player, 1);
        }
        const Sticks s = pad::sticks();
        const Vec forward = Vec{t.forward().x, t.forward().y, 0}.unit(), right = {forward.y, -forward.x, 0};
        const float gas = s.r2 - s.l2, fastest = gas > 0 ? 30 : 10, side = v.dot(right) * (1 - clamp(3 * dt, 0, 1));
        float speed = v.dot(forward);
        if (size(gas) < 0.05f) speed *= 1 - clamp(0.8f * dt, 0, 1);
        else if (gas * speed < 0 || size(speed) < fastest) speed += (gas * speed < 0 ? 20.0f : 11.0f) * gas * dt;
        v.x = forward.x * speed + right.x * side, v.y = forward.y * speed + right.y * side;
        float rise;
        if (underWater == 2) rise = size(s.leftY) > 0.12f ? s.leftY * 7 : 0;
        else rise = clamp((under + 0.1f - height) * 4, -4, 6); // down to the ground, and up with it
        if (underWater == 2 && height < under + 0.3f) rise = most(rise, 0.0f);
        if (at.z + t.high().z > water - 0.4f) rise = least(rise, 0.0f);
        v.z = mix(v.z, rise, clamp(5 * dt, 0, 1));
        const Vec up = t.up();
        native(Fact::SetSpin, n.car, Vec{4 * up.y, -4 * up.x, -1.3f * s.leftX * clamp(speed / 5, -1, 1)});
        native(Fact::LightNow, t.world({0, t.high().y + 5, 0.5f}), 190, 230, 255, 16.0f, 9.0f);
        return true;
    }
    void end(Handle car) {
        if (!isOn_) return;
        isOn_ = false;
        if (exists(car)) native(Fact::SetSpin, car, Vec{});
        const Handle me = powers::now().player;
        if (!player::lungs) native(Fact::Breath, me, -1.0f), native(Fact::PersonFlag, me, 211, true);
        if (!player::godMode) native(Fact::StaySeated, me, 0);
    }

private:
    bool isOn_ = false;
    uint64_t next_ = 0;
};
constinit Dive dive = {};

void move(const Now& n) {
    const bool l3 = (pad::held() & button::l3) != 0, isTap = l3 && !wasL3;
    wasL3 = l3;
    Vec v = n.velocity;
    bool isChanged = false;
    const Vec forward = n.carThing.forward();
    const float height = native<float>(Fact::HeightAbove, n.car, false), dt = n.gameSeconds;
    if (hop && isTap && height < 1.8f && n.ms - hopAt > 500) v.z += static_cast<float>(hop), isChanged = true, hopAt = n.ms;
    if (boost && l3) v += forward * (static_cast<float>(boost) * dt), isChanged = true;
    if (glue && height > 1.2f && height < 5) v.z -= 25 * dt, isChanged = true;
    if (pull && height > 1.2f) {
        static constexpr float factor[] = {1, 0.165f, 0.378f, 0.06f, 2.2f};
        v.z += (1 - factor[pull]) * gravity * dt, isChanged = true;
    }
    if (onWater && sea.drive(n, v, height)) isChanged = true;
    if (!onWater) sea.forget();
    if (underWater && !onWater && dive.drive(n, v, height)) isChanged = true;
    if (!underWater || onWater) dive.end(n.car);
    if (isChanged) setVelocity(n.car, v);
}

// The way it drives by itself. The game slows down for the traffic whatever it is told, so in a hurry the traffic makes way,
// and a push from behind helps where the road is straight. Where the game brakes, for a bend, it is left alone.
constexpr int hurried = 0x1c023c, orderly = 0x104087;
constexpr float paces[] = {22, 45, 65};
class Pilot {
public:
    void start(const Now& n, const Vec& to, bool hasEnd) {
        to_ = to, hasEnd_ = hasEnd, startedAt_ = askedAt_ = n.ms, way_ = 0, isTold_ = false, brakedAt_ = 0, before_ = n.velocity.size();
        order(n);
    }
    void order(const Now& n) const {
        const float pace = paces[autopilot], pushy = autopilot ? 1 : 0;
        native(Fact::DriveSkill, n.player, 1.0f), native(Fact::DrivePush, n.player, pushy), native(Fact::DriveRace, n.player, pushy);
        if (hasEnd_) native(Fact::DriveTo, n.player, n.car, to_, pace, autopilot ? hurried : orderly, 3, 10.0f, 12.0f, 0, 0);
        else native(Fact::DriveAround, n.player, n.car, pace, autopilot ? hurried : orderly, 0);
    }
    // false: it has arrived
    bool frame(const Now& n) {
        const float speed = n.velocity.size(), left = hasEnd_ ? (to_ - n.place).flat() : 1e6f;
        if (left < 14) return false;
        if (n.ms - askedAt_ > 1000) askedAt_ = n.ms, native(Fact::DriveSpeed, n.player, paces[autopilot]);
        way_ += speed * n.gameSeconds;
        if (!isTold_ && n.ms - startedAt_ > 15000) isTold_ = true, report("autopilot: m/s on average ", "", static_cast<int64_t>(way_ / 15));
        if (autopilot && n.gameSeconds > 0) {
            toys::makeWay(n);
            const Vec forward = n.carThing.forward();
            const float gain = (speed - before_) / n.gameSeconds;
            const bool isBend = size(turned(headingOf(forward) - heading_)) > 0.12f * n.gameSeconds;
            if (gain < -2.5f || (isBend && speed > 20)) brakedAt_ = n.ms;
            const float height = native<float>(Fact::HeightAbove, n.car, false);
            if (n.ms - brakedAt_ > 700 && n.ms - startedAt_ > 1500 && speed > 5 && speed < paces[autopilot] && left > 60 + speed * 3 && height < 1.6f && n.velocity.dot(forward) > speed * 0.97f)
                setVelocity(n.car, n.velocity + forward * ((autopilot == 2 ? 9.0f : 6.0f) * n.gameSeconds));
            heading_ = headingOf(forward);
        }
        before_ = speed;
        return true;
    }
    void end(const Now& n) const {
        native(Fact::TasksStop, n.player, 0, 0, 1, 1, 0);
        native(Fact::DrivePush, n.player, 0.0f), native(Fact::DriveRace, n.player, 0.0f);
    }

private:
    Vec to_;
    bool hasEnd_ = false, isTold_ = false;
    uint64_t startedAt_ = 0, askedAt_ = 0, brakedAt_ = 0;
    float before_ = 0, heading_ = 0, way_ = 0;
};
constinit Pilot pilot = {};

void frame(const Now& n) {
    if (last && last != n.car) giveBack(last), handling.restore();
    last = n.car;
    if (!n.car) return sea.forget(), dive.end(last), void(autopilotNow = 0);
    if (n.ms >= again) again = n.ms + 250, repeatNow(n.car);
    if ((wasSafe && !safe) || (hadSpeed && !topSpeed) || (wasTyres && !tyres && !safe)) giveBack(n.car), again = 0;
    Handling::isWanted() ? handling.frame(n.car) : handling.restore();
    if (n.isDriving) move(n);
    if (rainbow && n.ms > rainbowAt) rainbowAt = n.ms + (rainbowPace == 0 ? 1500 : rainbowPace == 1 ? 600 : 180), paint(n.car, 3, rainbowStep++ % 12);
    if (glow) { // under the vehicle, through all colours without a step
        const float c = static_cast<float>(n.ms % 1000000) / 1000 * (rainbowPace == 0 ? 0.8f : rainbowPace == 1 ? 2.0f : 5.0f);
        const Vec low = n.carThing.low(), high = n.carThing.high();
        for (int i = 0; i < 4; i++) {
            const auto part = [&](float shift) { return static_cast<int>(128 + 127 * sine(c + static_cast<float>(i) * 0.7f + shift)); };
            native(Fact::LightNow, n.carThing.world({i % 2 ? high.x : low.x, i / 2 ? high.y * 0.6f : low.y * 0.6f, low.z + 0.25f}), part(0), part(2.1f), part(4.2f), 3.2f, 12.0f);
        }
    }
    if (autopilotNow && n.isDriving) {
        const Sticks s = pad::sticks();
        if (size(s.leftX) > 0.6f || s.l2 > 0.5f) { // the player takes the wheel
            pilot.end(n), autopilotNow = 0;
            say("Autopilot", "off, you drive");
        } else if (!pilot.frame(n)) {
            pilot.end(n), autopilotNow = 0;
            say("Autopilot", "you are there");
        }
    }
}

bool stop() {
    safe = clean = fuel = tyres = topSpeed = drift = hop = boost = onWater = underWater = glue = pull = rainbow = glow = 0;
    dive.end(last);
    enginePower = grip = brakes = 100;
    if (autopilotNow) pilot.end(powers::now());
    autopilotNow = 0;
    handling.restore();
    giveBack(last);
    last = {};
    return true;
}

bool canDrive() {
    if (powers::now().isDriving) return true;
    say("Autopilot", "sit at the wheel first");
    return false;
}

}

const Power driverPower = {"Driving", isOn, frame, stop};

void cars::driveToWaypoint() {
    const Now& n = powers::now();
    if (!canDrive()) return;
    const uint64_t mark = game<uint64_t>(Fact::Waypoint);
    const Vec to = isPointer(mark) && !at<uint8_t>(mark + 0x14a) ? Vec{at<float>(mark + 0xd0), at<float>(mark + 0xd4), n.place.z + 1} : Vec{};
    if (to.x == 0 && to.y == 0) return say("Autopilot", "set a waypoint first");
    pilot.start(n, to, true);
    autopilotNow = 1;
    say("Autopilot", "to the waypoint. Steer to take over");
}

void cars::driveAround() {
    const Now& n = powers::now();
    if (!canDrive()) return;
    pilot.start(n, {}, false);
    autopilotNow = 1;
    say("Autopilot", "just driving. Steer to take over");
}
void cars::autopilotChanged() {
    if (autopilotNow && powers::now().isDriving) pilot.order(powers::now());
}

}
