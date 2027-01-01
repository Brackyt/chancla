#include "cars.h"
#include "menu.h"
#include "parts.h"
#include "player.h"
#include "world.h"

namespace chancla {

int cars::nitro;
int cars::safe, cars::clean, cars::fuel, cars::tyres, cars::topSpeed, cars::enginePower = 100, cars::grip = 100, cars::drift, cars::brakes = 100, cars::hop, cars::boost, cars::onWater, cars::underWater,
    cars::glue, cars::pull, cars::rainbow, cars::rainbowPace = 1, cars::glow, cars::autopilot;
constexpr const char* const cars::underNames[] = {"Off", "On the sea floor", "Like a submarine"};
constexpr const char* const cars::autopilotNames[] = {"Calm", "Reckless", "Mine"};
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

// The game's own nitro, always full. A vehicle without gets the part for it, and where that does not fit, room for some.
class Nitro {
public:
    void frame(Handle car, uint64_t ms) {
        if (!(car == car_)) end(), car_ = car, since_ = 0;
        if (!native<bool>(Fact::NitroThere, car)) {
            if (!since_) since_ = ms, native(Fact::CarPartOn, car, 0x587b20f4u), report("nitro: this one had none");
            else if (!isOurs_ && ms - since_ > 1200) isOurs_ = true, native(Fact::NitroRoom, car, 100.0f), report("nitro: the part does not fit, it gets room");
            return;
        }
        native(Fact::NitroFill, car, 1.0f);
    }
    void end() {
        if (isOurs_ && exists(car_)) native(Fact::NitroRoom, car_, 0.0f);
        isOurs_ = false, car_ = {};
    }
    bool isOn() const { return static_cast<bool>(car_); }

private:
    Handle car_;
    uint64_t since_ = 0;
    bool isOurs_ = false;
};
constinit Nitro tank = {};

bool isOn() {
    return nitro || tank.isOn() || safe || clean || fuel || tyres || topSpeed || hop || boost || onWater || underWater || glue || pull || rainbow || painted || glow || autopilotNow || Handling::isWanted();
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
    nitro ? tank.frame(car, powers::now().ms) : tank.end();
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

// It drives by itself, with the two orders that the game gives a vehicle whose driver is the other one of the two: Calm is the
// usual one, Reckless the one for getting away from the police. The speed is only the upper end.
// Where the game does not take that order, the driver is told: with the style seen while the two got away, and with a plainer one
// for a vehicle that does not get going like that.
constexpr int asTheyFlee = 0x40389204, plainer = 0x180036;
enum Way : int { calm, reckless, mine };
Manner manner() {
    if (autopilot == mine) return tuned();
    if (autopilot == reckless) return recklessly();
    return {2, 35, 0x4199003, 0, 0, 1, 1, 0, true};
}

// How a trip went, to compare one way of driving with another.
struct Trip {
    uint32_t ms;
    float way;
    int hits, stuck;
    void tell(Text& out) const {
        if (ms < 1000) return void(out << "-");
        out << static_cast<int>(way / static_cast<float>(ms) * 3600) << " km/h, " << hits << (hits == 1 ? " hit, " : " hits, ") << stuck << " stuck";
    }
};
Trip trips[2];

class Pilot {
public:
    void start(const Now& n, const Vec& to, bool hasEnd) {
        to_ = to, hasEnd_ = hasEnd, isPlain_ = false, startedAt_ = toldAt_ = movedAt_ = n.ms, way_ = fastest_ = 0, from_ = n.place, nextLine_ = n.ms + 10000, backUntil_ = roundUntil_ = pushesSince_ = changedAt_ = 0, tries_ = 0, isPlainer_ = false, nearest_ = 1e9f;
        if (trips[0].ms >= 1000) trips[1] = trips[0];
        trips[0] = {}, sampledAt_ = n.ms, sampled_ = n.velocity.size();
        order(n);
    }
    void changed(const Now& n) { changedAt_ = n.ms; } // told again once the player leaves the row alone for a moment
    // Another way of driving: what did not work with the one before may work with this one.
    void anew(const Now& n) { isPlain_ = false, tries_ = 0, nearest_ = 1e9f, startedAt_ = n.ms, from_ = n.place, order(n); }
    void order(const Now& n) {
        constexpr int usual = 3; // of the ways to look for a road
        Manner m = manner();
        const bool isGetaway = m.mode == getaway, isOrder = m.mode && !isPlain_ && have<Fact::DriveAuto, Fact::DriveAutoOn, Fact::DriveEnd>() && (isGetaway ? !hasEnd_ || known(Fact::CarMind) : hasEnd_);
        if (isGetaway && !isOrder) m.style = isPlainer_ ? plainer : asTheyFlee, m.speed = least(m.speed, 62.0f), m.brake = most(m.brake, 1);
        if (roundUntil_) m.style |= otherSide;
        constexpr int boat = 9;
        const bool isBoat = n.carThing.carType() == boat;
        if (isAuto_) stopAuto();
        toldAt_ = n.ms, given_ = m.speed, changedAt_ = 0;
        skilled(n.player), native(Fact::DrivePush, n.player, m.push);
        if (m.race > 0) native(Fact::DriveRace, n.player, m.race);
        if (isBoat) return void(hasEnd_ ? native(Fact::DriveTo, n.player, n.car, to_, 28.0f, drivesFast, usual, 10.0f, 12.0f, 0, 0) : native(Fact::DriveAround, n.player, n.car, 28.0f, drivesFast, 0));
        trust(n.car, m.brakes, m.bends);
        if (isOrder) {
            isAuto_ = true, on_ = n.car;
            native(Fact::DriveAutoMay, n.car, true), native(Fact::DriveAuto, n.car, m.mode, hasEnd_ ? to_ : n.place + n.carThing.forward() * 200, m.speed, m.style);
            native(Fact::DriveAutoOn, n.car, true);
        } else {
            const int style = hasEnd_ ? m.style | alongTheRoute : m.style & ~alongTheRoute;
            if (hasEnd_ && isPlain_ && !isGetaway) native(Fact::DriveTo, n.player, n.car, to_, m.speed, m.style & ~alongTheRoute, usual, 10.0f, 12.0f, 0, 0);
            else native(Fact::DriveAround, n.player, n.car, m.speed, style, hasEnd_);
            if (!isPlain_ || isGetaway) native(Fact::DriveStyle, n.player, style);
        }
        char room[110];
        Text t(room);
        t << "mode " << m.mode << " style ", t.hex(static_cast<uint32_t>(m.style)), t << " most " << static_cast<int>(m.speed) << " push ", t.tenths(m.push), t << " race ", t.tenths(m.race);
        t << " brakes ", t.tenths(m.brakes), t << " bends ", t.tenths(m.bends), t << " our brake " << m.brake << " backs up " << (m.backsUp ? 1 : 0);
        report("autopilot: ", t.c_str());
    }
    // false: it has arrived
    bool frame(const Now& n) {
        constexpr int backwards = 3;
        Manner m = manner();
        if (m.mode == getaway && !isAuto_) m.speed = least(m.speed, 62.0f), m.brake = most(m.brake, 1);
        const bool isBold = autopilot != calm;
        const float left = hasEnd_ ? (to_ - n.place).flat() : 1e6f, speed = n.velocity.size();
        if (speed > 1.5f) movedAt_ = n.ms;
        // A waypoint beside the road cannot be reached. Standing still near it is as good as it gets.
        // And somebody in a hurry drives past it.
        nearest_ = least(nearest_, left);
        if (left < 14 || (left < 90 && n.ms - movedAt_ > 5000) || (isBold && nearest_ < 45 && left > nearest_ + 6)) return false;
        if (isAuto_ && hasEnd_ && m.mode == getaway) {
            route(n);
            if (left > nearest_ + 1000) isPlain_ = true, nearest_ = left, report("autopilot: the getaway goes somewhere else, the driver takes the route"), order(n);
        }
        way_ += speed * n.gameSeconds, fastest_ = most(fastest_, speed);
        measure(n, speed);
        if (n.ms > nextLine_) line(n);
        if (backUntil_) { // out of what it stands in front of, and then on
            if (n.ms > backUntil_) backUntil_ = 0, movedAt_ = n.ms, order(n);
            return true;
        }
        if (changedAt_ && n.ms - changedAt_ > 500) anew(n);
        // The game's autopilot does not take every car everywhere. Then the driver is told.
        if (isAuto_ && !isPlain_ && n.ms - startedAt_ > 6000 && (n.place - from_).flat() < 4) isPlain_ = true, report("autopilot: the car does not go by itself, the driver does"), order(n);
        if (isAuto_ && known(Fact::DriveAutoIs) && n.ms - toldAt_ > 2000 && !native<bool>(Fact::DriveAutoIs, n.car)) {
            isPlain_ = ++tries_ > 3;
            report(isPlain_ ? "autopilot: the car does not go by itself, the driver does" : "autopilot: the game ended it, told again"), order(n);
        }
        if (roundUntil_ && n.ms > roundUntil_) roundUntil_ = 0, order(n);
        // It pushes somebody who does not go: back, and then around, on the other side of the road if need be.
        if (isBold && m.backsUp && pushesSince_ && n.ms - pushesSince_ > 1000) {
            report("autopilot: behind somebody who does not go, around them");
            const uint32_t back = roundUntil_ ? 2200 : 1400; // the second time from further away
            stopAuto(), trips[0].stuck++, pushesSince_ = 0, roundUntil_ = n.ms + back + 6000, backUntil_ = n.ms + back + 100;
            native(Fact::DriveBrake, n.player, n.car, backwards, back);
            return true;
        }
        const uint64_t patience = isBold ? 4500 : 25000; // calm, it waits at lights
        if (m.backsUp && n.ms - movedAt_ > patience) {
            report("autopilot: stood still, backs up");
            stopAuto(), trips[0].stuck++, backUntil_ = n.ms + 1400;
            native(Fact::DriveBrake, n.player, n.car, backwards, 1300);
        }
        if (isBold && n.ms >= nextLook_) nextLook_ = n.ms + 200, brake(n, m, left);
        return true;
    }
    void end(const Now& n) {
        stopAuto(), trust({}, 1, 1), tellEnd();
        native(Fact::TasksStop, n.player, 0, 0, 1, 1, 0);
    }
    void leave() { stopAuto(), trust({}, 1, 1), tellEnd(); } // the player got out

private:
    // The getaway follows no route by itself: whoever flees does not care where to. But the part of it that picks the roads is the
    // same one that takes the player's route for everybody else, and it looks at its style again and again. So the route is
    // switched on there, and the speed as well: the game's own calls only reach the order on top.
    void route(const Now& n) {
        const Orders told(n.carThing);
        bool isIn = false;
        for (int i = 0; i < told.count; i++) {
            const Orders::One& o = told.one[i];
            isIn = isIn || o.kind == Orders::flee;
            if (!isIn || o.kind == Orders::bend) continue;
            const int style = at<int>(o.place + Orders::style);
            if (!(style & alongTheRoute)) putAt(o.place + Orders::style, style | alongTheRoute);
            if (o.kind == Orders::flee && at<float>(o.place + Orders::speed) != given_) putAt(o.place + Orders::speed, given_);
        }
    }
    // What the driver takes the vehicle for: how well it brakes and holds in a bend. 1 is what the game gives everybody.
    void trust(Handle car, float brakes, float bends) {
        if (car == trusted_ && brakes == brakes_ && bends == bends_) return;
        if (trusted_ && !(car == trusted_) && exists(trusted_)) native(Fact::DriveCare, trusted_, 1.0f, 1.0f, 1.0f);
        const bool isUsual = brakes == 1 && bends == 1;
        if (car && (!isUsual || car == trusted_)) native(Fact::DriveCare, car, brakes, 1.0f, bends);
        trusted_ = isUsual ? Handle{} : car, brakes_ = brakes, bends_ = bends;
    }
    // Ten times a second. Losing more speed at once than any brakes can take is a hit.
    void measure(const Now& n, float speed) {
        const uint64_t passed = n.ms - sampledAt_;
        if (passed < 100) return;
        sampledAt_ = n.ms;
        const float lost = sampled_ - speed;
        sampled_ = speed;
        if (passed > 1000) return; // the game stood still
        trips[0].ms += static_cast<uint32_t>(passed), trips[0].way += speed * static_cast<float>(passed) / 1000;
        if (lost > 4 && lost > 0.04f * static_cast<float>(passed) && n.ms - hitAt_ > 700) hitAt_ = n.ms, trips[0].hits++;
    }
    void tellEnd() {
        char room[90];
        Text t(room);
        trips[0].tell(t);
        report("autopilot: this trip: ", t.c_str());
    }
    void stopAuto() {
        if (!isAuto_) return;
        isAuto_ = false;
        if (!exists(on_)) return;
        native(Fact::DriveAutoOn, on_, false), native(Fact::DriveEnd, on_);
    }
    void setSpeed(const Now& n, float speed) {
        given_ = speed, native(Fact::DriveSpeed, n.player, speed);
    }
    // The game's driver steers around whoever is in the way, and that needs speed. So this brakes only for what is right in
    // front, as late as the brakes allow or as early as the player wants, and to a little more than what the one ahead drives.
    void brake(const Now& n, const Manner& m, float left) {
        static constexpr struct { float slowing, side; } kinds[] = {{0, 0}, {9.5f, 1.6f}, {6.5f, 1.9f}, {4, 2.2f}}; // m/s2, m
        static Near near[12];
        const auto [slowing, wide] = kinds[most(0, least(m.brake, size(kinds) - 1))];
        const Vec ahead = n.carThing.forward();
        const float speed = n.velocity.dot(ahead);
        const float fastest = m.speed;
        bool isPushing = false;
        float want = fastest;
        if (left < 150) want = least(want, 13.0f + left * 0.2f);
        const int found = nearest(Kind::Car, n.place + ahead * 40, 55, near, size(near), [&](Thing t) { return t != n.carThing; });
        for (int i = 0; i < found; i++) {
            const Vec to = near[i].place - n.place;
            const float far = to.dot(ahead), side = ahead.x * to.y - ahead.y * to.x;
            if (far < 3 || size(to.z) > 5) continue;
            const Handle h = handleOf(near[i].thing);
            if (!h) continue;
            const Vec its = velocityOf(h);
            const float along = its.dot(ahead), across = ahead.x * its.y - ahead.y * its.x, gap = most(far - 5.5f, 0.0f), closing = speed - along;
            if (gap < 2 && size(side) < 1.8f && size(along) < 4 && size(speed) < 5) isPushing = true;
            if (closing <= 0 || !m.brake) continue;
            const float there = side + across * least(2.5f, gap / most(closing, 1.0f)); // where it is when we get to it
            if (size(there) > (along < -2 ? 1.1f : wide)) continue;
            const float theirs = most(along, 0.0f), room = most(gap - 1, 0.0f);
            want = least(want, root(theirs * theirs + 2 * slowing * room) + (gap < 2.5f ? 1.0f : 2.0f));
        }
        if (!isPushing) pushesSince_ = 0;
        else if (!pushesSince_) pushesSince_ = n.ms;
        if (roundUntil_) want = most(want, 7.0f); // at a walking pace nobody gets around anything
        want = want > given_ ? least(want, given_ + 3) : want; // down at once, up in steps
        if (size(want - given_) > 0.5f || (want == fastest && given_ != want)) setSpeed(n, want);
    }
    void line(const Now& n) {
        nextLine_ = n.ms + 10000;
        report("autopilot: m/s on average ", "", static_cast<int64_t>(way_ / 10)), report("autopilot: m/s at most ", "", static_cast<int64_t>(fastest_));
        if (hasEnd_) report("autopilot: m to go, as the crow flies ", "", static_cast<int64_t>((to_ - n.place).flat()));
        if (autopilot == reckless && !isAuto_ && !isPlainer_ && way_ < 80 && fastest_ < 14 && !backUntil_ && !roundUntil_) isPlainer_ = true, report("autopilot: slow that way, the plainer one"), order(n);
        way_ = fastest_ = 0;
    }

    Vec to_, from_;
    Handle on_, trusted_; // the vehicle that has the order, and the one whose driver thinks otherwise of it
    bool hasEnd_ = false, isAuto_ = false, isPlain_ = false, isPlainer_ = false;
    uint64_t startedAt_ = 0, toldAt_ = 0, movedAt_ = 0, nextLine_ = 0, nextLook_ = 0, backUntil_ = 0, roundUntil_ = 0, pushesSince_ = 0, changedAt_ = 0, sampledAt_ = 0, hitAt_ = 0;
    float way_ = 0, fastest_ = 0, given_ = 0, brakes_ = 1, bends_ = 1, sampled_ = 0, nearest_ = 0;
    int tries_ = 0;
};
constinit Pilot pilot = {};

void frame(const Now& n) {
    if (last && last != n.car) giveBack(last), handling.restore();
    last = n.car;
    if (!n.car) {
        if (autopilotNow) pilot.leave();
        autopilotNow = 0;
        tank.end();
        return sea.forget(), dive.end(last);
    }
    if (n.ms >= again) again = n.ms + 250, repeatNow(n.car);
    if ((wasSafe && !safe) || (hadSpeed && !topSpeed) || (wasTyres && !tyres && !safe)) giveBack(n.car), again = 0;
    Handling::isWanted() ? handling.frame(n.car) : handling.restore();
    if (n.isDriving) move(n);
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
    tank.end();
    nitro = safe = clean = fuel = tyres = topSpeed = drift = hop = boost = onWater = underWater = glue = pull = rainbow = glow = 0;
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
    Vec to;
    if (!world::waypointAt(to)) return say("Autopilot", "set a waypoint first");
    to.z = n.place.z + 1;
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
bool cars::isAutopilot() { return autopilotNow != 0; }
void cars::stopAutopilot() {
    if (!autopilotNow) return say("Autopilot", "it is not driving");
    pilot.end(powers::now()), autopilotNow = 0;
    say("Autopilot", "off, you drive");
}
void cars::autopilotChanged() {
    if (autopilotNow && powers::now().isDriving) pilot.anew(powers::now());
}
void cars::tuningChanged() {
    option::save(), autopilot = mine;
    if (autopilotNow && powers::now().isDriving) pilot.changed(powers::now());
}
void cars::tellTrip(int which, Text& out) { trips[which].tell(out); }

}
