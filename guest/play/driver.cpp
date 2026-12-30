#include "cars.h"
#include "menu.h"
#include "parts.h"
#include "player.h"

namespace chancla {

int cars::safe, cars::clean, cars::fuel, cars::tyres, cars::topSpeed, cars::enginePower = 100, cars::grip = 100, cars::drift, cars::brakes = 100, cars::hop, cars::boost, cars::onWater, cars::underWater,
    cars::glue, cars::pull, cars::rainbow, cars::rainbowPace = 1, cars::glow, cars::autopilot, cars::seenMode, cars::seenStyle, cars::seenSpeed, cars::seenPreset;
constexpr const char* const cars::underNames[] = {"Off", "On the sea floor", "Like a submarine"};
constexpr const char* const cars::autopilotNames[] = {"Calm", "Getaway", "Flat out", "Like they did"};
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
Handle painted; // by the rainbow
bool wasL3;
uint64_t pressedL3;

bool isDrivenAlong();
bool isOn() {
    return safe || clean || fuel || tyres || topSpeed || hop || boost || onWater || underWater || glue || pull || rainbow || painted || glow || autopilotNow || Handling::isWanted() || isDrivenAlong();
}

void giveBack(Handle car) {
    if (!exists(car)) return;
    if (wasSafe && !isMadeStrong(car)) native(Fact::SetInvincible, car, false), native(Fact::CarDents, car, true), native(Fact::CarBreak, car, true);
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
    // With a boost on the same button, only a short tap is a hop.
    const bool l3 = (pad::held() & button::l3) != 0;
    if (l3 && !wasL3) pressedL3 = n.ms;
    const bool isTap = boost ? !l3 && wasL3 && n.ms - pressedL3 < 220 : l3 && !wasL3;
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

// What a vehicle was told by the game: the order itself, and what that is made of further down.
struct Orders {
    struct One { uint64_t place; uint32_t type; } one[6];
    int count = 0;
    explicit Orders(Thing car) {
        if (!car || !known(Fact::CarMind)) return;
        const uint64_t mind = routine<uint64_t(uint32_t)>(Fact::CarMind)(car.id()), tree = isPointer(mind) ? at<uint64_t>(mind + 0x78) : 0;
        if (!isPointer(tree)) return;
        const uint32_t slot = at<uint32_t>(tree + 0x10);
        for (uint64_t task = slot < 8 ? at<uint64_t>(tree + 0x20 + 8ull * slot) : 0; isPointer(task) && count < size(one); task = at<uint64_t>(task + 0x20)) {
            const uint32_t type = at<uint32_t>(task + 0xd0) & 0x7ff;
            if (type < 0x1c0 || type > 0x240) return; // nothing about driving
            one[count++] = {task, type};
            if (at<int>(task + 0x68) <= 0) return;
        }
    }
};
int presetOf(Thing car) {
    const uint64_t habits = car && known(Fact::CarHabits) ? routine<uint64_t(uint32_t)>(Fact::CarHabits)(car.id()) : 0;
    const int preset = isPointer(habits) ? at<int>(habits + 0xe58) : -1;
    return preset <= 32 ? preset : -1; // there are 33
}
constexpr uint32_t byItself = 0x1e2, alongRoads = 0x1d2, onRoad = 0x1ce; // kinds of them

// How the other one of the two drives, seen while the player sits beside them. With stars it is remembered.
class Lesson {
public:
    void frame(const Now& n) {
        if (n.ms < next_) return;
        next_ = n.ms + 500;
        const Orders told(n.carThing);
        if (!told.count) return;
        const Orders::One& first = told.one[0];
        const Orders::One& how = first.type == byItself ? first : told.one[told.count - 1];
        const int mode = first.type == byItself ? at<int>(first.place + 0x248) : 0, style = at<int>(how.place + 0x140), stars = native<int>(Fact::WantedLevel, n.player);
        const float speed = at<float>(how.place + 0x1d4);
        const int preset = presetOf(n.carThing);
        if (mode != mode_ || style != style_ || speed != speed_ || stars != stars_ || preset != preset_) {
            mode_ = mode, style_ = style, speed_ = speed, stars_ = stars, preset_ = preset;
            report("they drive: stars ", "", stars), report("they drive: kind ", "", first.type), report("they drive: mode ", "", mode), report("they drive: style ", "", static_cast<uint32_t>(style));
            report("they drive: m/s at most ", "", static_cast<int64_t>(speed)), report("they drive: profile ", "", preset);
        }
        if (stars < 1 || n.velocity.size() < 8 || !(speed > 5 && speed < 400) || mode < 0 || mode > 4 || !style) return;
        const int whole = static_cast<int>(speed);
        if (seenStyle == style && seenMode == mode && seenSpeed == whole && seenPreset == preset) return;
        const bool isFirst = !seenStyle;
        seenMode = mode, seenStyle = style, seenSpeed = whole, seenPreset = preset;
        option::save();
        if (isFirst) say("Autopilot", "saw how they drive. Try Like they did");
    }

private:
    uint64_t next_ = 0;
    int mode_ = -1, style_ = 0, stars_ = -1, preset_ = -2;
    float speed_ = 0;
};
constinit Lesson lesson = {};
bool isDrivenAlong() { return powers::now().car && !powers::now().isDriving && known(Fact::CarMind); }

// It drives by itself. The game has one order for a vehicle whose driver is the other one of the two, with several modes. Read in
// its code: 2 is how they usually drive. 3, after "Speed up", always brakes for vehicles and people. 4 takes both of that out and
// goes around them instead, and that is what gets away from somebody. The speed is only the upper end.
struct Manner {
    int mode;
    float speed; // m/s, at most
    int style;
    float push;
};
constexpr int alongTheRoute = 0x4000000;
constexpr Manner manners[] = {{2, 35, 0x4199003, 0}, {4, 62, 0x109034, 0.5f}, {0, 62, 0x180036, 1}};
Manner manner() {
    if (autopilot < size(manners)) return manners[autopilot];
    return seenStyle ? Manner{seenMode, static_cast<float>(seenSpeed), seenStyle, 0.5f} : manners[1];
}
class Pilot {
public:
    void start(const Now& n, const Vec& to, bool hasEnd) {
        to_ = to, hasEnd_ = hasEnd, isPlain_ = false, startedAt_ = toldAt_ = movedAt_ = n.ms, way_ = fastest_ = 0, from_ = n.place, nextLine_ = n.ms + 10000, backUntil_ = 0, tries_ = 0;
        order(n);
    }
    void order(const Now& n) {
        constexpr int usual = 3; // of the ways to look for a road
        const Manner m = manner();
        constexpr int boat = 9;
        const bool isBoat = n.carThing.carType() == boat;
        if (isAuto_) stopAuto();
        toldAt_ = n.ms, given_ = m.speed;
        skilled(n.player), native(Fact::DrivePush, n.player, m.push);
        if (isBoat) return void(hasEnd_ ? native(Fact::DriveTo, n.player, n.car, to_, 28.0f, drivesFast, usual, 10.0f, 12.0f, 0, 0) : native(Fact::DriveAround, n.player, n.car, 28.0f, drivesFast, 0));
        careful(n.car, brakes_());
        if (autopilot == 3 && seenStyle && seenPreset >= 0) {
            if (!hasPreset_) before_ = presetOf(n.carThing), hasPreset_ = before_ >= 0, withPreset_ = n.car;
            if (hasPreset_ && before_ != seenPreset) native(Fact::DrivePreset, n.car, seenPreset);
        } else presetBack();
        if (hasEnd_ && m.mode && !isPlain_ && have<Fact::DriveAuto, Fact::DriveAutoOn, Fact::DriveEnd>()) {
            isAuto_ = true, on_ = n.car;
            native(Fact::DriveAutoMay, n.car, true), native(Fact::DriveAuto, n.car, m.mode, to_, m.speed, m.style);
            native(Fact::DriveAutoOn, n.car, true), native(Fact::DriveAutoFree, n.car, m.mode > 2);
        } else {
            const int style = hasEnd_ ? m.style | alongTheRoute : m.style & ~alongTheRoute;
            if (hasEnd_ && isPlain_) native(Fact::DriveTo, n.player, n.car, to_, m.speed, m.style & ~alongTheRoute, usual, 10.0f, 12.0f, 0, 0);
            else native(Fact::DriveAround, n.player, n.car, m.speed, style, hasEnd_);
            if (!isPlain_) native(Fact::DriveStyle, n.player, style);
        }
    }
    // false: it has arrived
    bool frame(const Now& n) {
        const float left = hasEnd_ ? (to_ - n.place).flat() : 1e6f, speed = n.velocity.size();
        if (speed > 1.5f) movedAt_ = n.ms;
        // A waypoint beside the road cannot be reached. Standing still near it is as good as it gets.
        if (left < 14 || (left < 90 && n.ms - movedAt_ > 5000)) return false;
        way_ += speed * n.gameSeconds, fastest_ = most(fastest_, speed);
        if (n.ms > nextLine_) line(n);
        if (backUntil_) { // out of what it stands in front of, and then on
            if (n.ms > backUntil_) backUntil_ = 0, movedAt_ = n.ms, order(n);
            return true;
        }
        // The game's autopilot does not take every car everywhere. Then the driver is told, as in other menus.
        if (isAuto_ && !isPlain_ && n.ms - startedAt_ > 6000 && (n.place - from_).flat() < 4) isPlain_ = true, report("autopilot: the car does not go by itself, the driver does"), order(n);
        if (isAuto_ && known(Fact::DriveAutoIs) && n.ms - toldAt_ > 2000 && !native<bool>(Fact::DriveAutoIs, n.car)) {
            isPlain_ = ++tries_ > 3;
            report(isPlain_ ? "autopilot: the car does not go by itself, the driver does" : "autopilot: the game ended it, told again"), order(n);
        }
        const uint64_t patience = autopilot ? 4500 : 25000; // calm, it waits at lights
        if (n.ms - movedAt_ > patience) {
            constexpr int backwards = 3;
            report("autopilot: stood still, backs up");
            stopAuto(), backUntil_ = n.ms + 1400;
            native(Fact::DriveBrake, n.player, n.car, backwards, 1300);
        }
        if (brakes_() && n.ms >= nextLook_) nextLook_ = n.ms + 200, brake(n, left);
        return true;
    }
    void end(const Now& n) {
        stopAuto(), presetBack();
        careful(n.car, false);
        native(Fact::TasksStop, n.player, 0, 0, 1, 1, 0);
    }
    void leave() { stopAuto(), presetBack(), isCareful_ = false; } // the player got out

private:
    void presetBack() { // which of its profiles the game had for this vehicle
        if (hasPreset_ && exists(withPreset_)) native(Fact::DrivePreset, withPreset_, before_);
        hasPreset_ = false;
    }
    static bool brakes_() { return autopilot == 1 || autopilot == 2; }
    void careful(Handle car, bool on) { // brakes sooner and takes corners a little slower than it could
        if (on == isCareful_ || !exists(car)) return;
        isCareful_ = on, native(Fact::DriveCare, car, on ? 0.8f : 1.0f, 1.0f, on ? 0.9f : 1.0f);
    }
    void stopAuto() {
        if (!isAuto_) return;
        isAuto_ = false;
        if (!exists(on_)) return;
        native(Fact::DriveAutoFree, on_, false), native(Fact::DriveAutoOn, on_, false), native(Fact::DriveEnd, on_);
    }
    void setSpeed(const Now& n, float speed) {
        given_ = speed, native(Fact::DriveSpeed, n.player, speed);
        if (!isAuto_) return;
        const Orders told(n.carThing); // that reaches the order only, not what it already made of it
        for (int i = 1; i < told.count; i++)
            if (told.one[i].type == alongRoads || told.one[i].type == onRoad) putAt(told.one[i].place + 0x1d4, speed);
    }
    // In a getaway and flat out the game's driver does not wait behind anybody, it only steers around them. So this brakes: late, and to a little
    // more than what the one ahead drives, so that it still goes past. 
    void brake(const Now& n, float left) {
        static Near near[12];
        const Vec ahead = n.carThing.forward();
        const float speed = n.velocity.dot(ahead);
        const float fastest = manner().speed;
        float want = fastest;
        if (left < 90) want = least(want, 13.0f + left * 0.2f);
        const int found = nearest(Kind::Car, n.place + ahead * 40, 55, near, size(near), [&](Thing t) { return t != n.carThing; });
        for (int i = 0; i < found; i++) {
            const Vec to = near[i].place - n.place;
            const float far = to.dot(ahead), side = ahead.x * to.y - ahead.y * to.x;
            if (far < 3 || size(to.z) > 5) continue;
            const Handle h = handleOf(near[i].thing);
            if (!h) continue;
            const Vec its = velocityOf(h);
            const float along = its.dot(ahead), across = ahead.x * its.y - ahead.y * its.x, gap = most(far - 5.5f, 0.0f), closing = speed - along;
            if (closing <= 0) continue;
            const float there = side + across * least(2.5f, gap / most(closing, 1.0f)); // where it is when we get to it
            if (size(there) > (along < -2 ? 1.3f : 2.0f)) continue;
            const float theirs = most(along, 0.0f), room = most(gap - 2 - 0.3f * (speed - theirs), 0.0f);
            want = least(want, root(theirs * theirs + 2 * 6.5f * room) + (gap < 2.5f ? 1.0f : 1 + 3 * least(1.0f, theirs / 8)));
        }
        want = want > given_ ? least(want, given_ + 3) : want; // down at once, up in steps
        if (size(want - given_) > 0.5f || (want == fastest && given_ != want)) setSpeed(n, want);
    }
    void line(const Now& n) {
        nextLine_ = n.ms + 10000;
        report("autopilot: m/s on average ", "", static_cast<int64_t>(way_ / 10)), report("autopilot: m/s at most ", "", static_cast<int64_t>(fastest_));
        way_ = fastest_ = 0;
    }

    Vec to_, from_;
    Handle on_, withPreset_; // the vehicle that has the order
    int before_ = -1;
    bool hasPreset_ = false;
    bool hasEnd_ = false, isAuto_ = false, isPlain_ = false, isCareful_ = false;
    uint64_t startedAt_ = 0, toldAt_ = 0, movedAt_ = 0, nextLine_ = 0, nextLook_ = 0, backUntil_ = 0;
    float way_ = 0, fastest_ = 0, given_ = 0;
    int tries_ = 0;
};
constinit Pilot pilot = {};

void frame(const Now& n) {
    if (last && last != n.car) giveBack(last), handling.restore();
    last = n.car;
    if (!n.car) {
        if (autopilotNow) pilot.leave();
        autopilotNow = 0;
        return sea.forget(), dive.end(last);
    }
    if (n.ms >= again) again = n.ms + 250, repeatNow(n.car);
    if ((wasSafe && !safe) || (hadSpeed && !topSpeed) || (wasTyres && !tyres && !safe)) giveBack(n.car), again = 0;
    Handling::isWanted() ? handling.frame(n.car) : handling.restore();
    if (n.isDriving) move(n);
    else lesson.frame(n);
    if (rainbow && painted != n.car) painted = n.car, notePaint(n.car);
    if (!rainbow && painted) paintAsBefore(painted), painted = {};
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
    if (painted) paintAsBefore(painted), painted = {};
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
void cars::skilled(Handle driver) { native(Fact::DriveSkill, driver, 1.0f), native(Fact::DrivePush, driver, 0.0f), native(Fact::DriveRace, driver, 0.0f); }
void cars::stopAutopilot() {
    if (!autopilotNow) return say("Autopilot", "it is not driving");
    pilot.end(powers::now()), autopilotNow = 0;
    say("Autopilot", "off, you drive");
}
void cars::tellSeen(int, Text& out) {
    if (!seenStyle) return void(out << "Not yet");
    out << "Mode " << seenMode << ", " << seenSpeed * 36 / 10 << " km/h";
}
void cars::autopilotChanged() {
    if (autopilot == 3 && !seenStyle) say("Autopilot", "not seen yet, so like Getaway");
    if (autopilotNow && powers::now().isDriving) pilot.order(powers::now());
}

}
