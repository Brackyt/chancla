// The ramp car. The ramp is solid and nothing is thrown: the wheels of the others roll up on it, and how they tip, fly and
// land is the game's own physics. There are two ways to carry the ramp. The second works best: placed
// anew in each frame, with the speed of the car. What happens at the first hits goes into the log.
#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::ramp, toys::rampAngle = 1, toys::rampForce, toys::rampSlow = 1, toys::rampCamera = 1, toys::rampWay = 1, toys::rampTurned, toys::rampSide;
constexpr const char* const toys::rampAngles[] = {"Flat, 10 degrees", "Normal, 20 degrees", "Steep, 30 degrees"};
constexpr const char* const toys::rampSlows[] = {"Never", "The best ones", "Every time"};
constexpr const char* const toys::rampWays[] = {"1: fixed to the car", "2: moves with the car"};
constexpr const char* const toys::rampSides[] = {"Front", "Back", "Both"};

namespace {

using namespace toys;

constexpr uint64_t models[] = {0x4fa5457540944a1a, 0x450344a2bc79a5e2, 0xa31879ed14ab7034}; // prop_am_racing_ramp_papa_3x5_.0deg_01a
constexpr float unfoldTime = 0.75f, lipHeight = 0.05f, mostTilt = 0.12f;
enum Way : int { fixed, moving }; // the second works best
enum Side_ : int { front, back, sides };

// The vehicle as one of its ramps sees it: for the ramp at the back, forward is behind us.
struct Frame {
    Vec place, right, forward, up;
    float end, low; // the end that the ramp is at, and the lower side
    Vec own(const Vec& at) const { const Vec d = at - place; return {d.dot(right), d.dot(forward), d.dot(up)}; }
    Vec world(const Vec& at) const { return place + right * at.x + forward * at.y + up * at.z; }
};

// One vehicle that met the ramp, until it is back on the road.
struct Contact {
    Handle who;
    Vec from, left;
    uint64_t since, leftAt;
    float ownHeight, ownUp, closing, before; // the last two: how fast we came nearer, and how fast it was
    float highest, rise, after;              // the most of all of these since then
    bool touched, rides, flies;
};

bool isBackwards[size(models)]; // the model has its high end at the other side than we think
int thrown;
uint64_t slowAgain;
int passesEnded;

class Ramp {
public:
    constexpr explicit Ramp(int side) : side_(side) {}

    bool isWanted() const { return ramp && (rampSide == side_ || rampSide == sides); }
    bool isOn() const {
        if (isWanted() || thing_ || isComing_) return true;
        for (const Contact& c : contacts_)
            if (c.who) return true;
        return false;
    }
    void setAnew() { set_ = 9; }

    void came(Handle h, int angle) {
        isComing_ = false;
        if (!h) return void(ramp = 0);
        if (!isWanted() || thing_) return remove(h);
        thing_ = h, angle_ = angle, open_ = 0;
    }

    void takeAway() {
        if (exists(thing_)) {
            if (way_ == fixed) native(Fact::Detach, thing_, true, false);
            native(Fact::PassEnd, thing_);
            remove(thing_);
        }
        if (exists(car_)) native(Fact::PassEnd, car_), passesEnded++; // the other ramp asks again
        thing_ = car_ = {}, angle_ = way_ = isSolid_ = -1, open_ = tilt_ = 0, set_ = 9;
        isComing_ = isTold_ = false, looks_ = flat_ = notes_ = 0, next_ = openSince_ = passAt_ = 0;
        forget();
    }
    void forget() {
        for (Contact& c : contacts_) c = {};
    }

    void frame(const Now& n) {
        if (thing_ && (!isWanted() || !n.car || !exists(thing_) || (car_ && n.car != car_) || angle_ != rampAngle)) takeAway();
        judge(n);
        if (!isWanted() || !n.car) return;
        if (!thing_) {
            if (isComing_ || n.inScene) return;
            const float at = side_ == front ? 7.0f : -7.0f;
            isComing_ = maker::add({.kind = Kind::Object, .model = models[rampAngle], .place = n.place + ahead(n.heading) * at + Vec{0, 0, 1}, .heading = n.heading, .tag = side_ * 8 + rampAngle, .done = made});
            if (!isComing_) ramp = 0, say("Ramp car", maker::lastProblem());
            return;
        }
        sit(n);
        if (!thing_ || n.inScene) return;
        if (open_ >= 1) lookAtIt(n);
        if (n.isDriving) hunt(n);
    }

    static void made(Handle h, int tag);

private:
    Frame frameOf(const Now& n) const {
        const Thing& t = n.carThing;
        if (side_ == front) return {t.place(), t.right(), t.forward(), t.up(), t.high().y - 0.2f, t.low().z + 0.03f};
        return {t.place(), t.right() * -1.0f, t.forward() * -1.0f, t.up(), -t.low().y - 0.2f, t.low().z + 0.03f};
    }

    // Only with our own vehicle: everybody else meets the ramp and the vehicle as they are.
    void passOurs(const Now& n) { native(Fact::PassThrough, thing_, n.car, false); }
    void makeSolid(bool is) { native(Fact::Collision, thing_, is, true, is); }

    // Where the ramp is in the axes of its frame. It turns around the lower edge at the vehicle, so that the lip is what moves.
    struct Pose { Vec at; float pitch; bool isTurned; };
    Pose poseOf(const Thing& prop) const {
        const Vec low = prop.low(), high = prop.high();
        const float back = 1 - open_, swing = back * back * 1.35f - sine(open_ * pi) * 0.06f; // comes down hard and settles
        const float angle = swing + tilt_;
        // As the model comes, its high end is far away. It has to be at the vehicle, so usually it is turned round.
        const bool isTurned = isBackwards[angle_] == (rampTurned != 0);
        const float far = isTurned ? high.y : -low.y, up = -low.z, side = (isTurned ? 1.0f : -1.0f) * (low.x + high.x) / 2;
        return {{side, end_ + cosine(angle) * far - sine(angle) * up, base_ + sine(angle) * far + cosine(angle) * up}, angle, isTurned};
    }

    // The road under the lip: the ramp follows it, so that it neither digs in nor leaves a step. Looks a little ahead of the
    // lip, where the ramp itself is not in the way.
    void followRoad(const Now& n, const Frame& f) {
        if (n.ms < next_) return;
        next_ = n.ms + 50;
        const Vec lip = f.world({0, end_ + cosine(tilt_) * length_, base_ + sine(tilt_) * length_}), before = f.world({0, end_ + length_ + 0.3f, base_});
        float road;
        if (!surfaceBelow({before.x, before.y, lip.z + 1.2f}, road) || size(lip.z - road) > 1.5f) return; // in the air, or at an edge
        const float to = clamp(tilt_ + (road + lipHeight - lip.z) / length_, -mostTilt, mostTilt);
        tilt_ += (to - tilt_) * (to > tilt_ ? 0.7f : 0.25f); // up at once, down gently
    }

    void sit(const Now& n) {
        const Thing prop = thingOf(thing_);
        if (!prop) return takeAway();
        const Frame f = frameOf(n);
        const Vec low = prop.low(), high = prop.high();
        length_ = clamp(high.y - low.y, 1, 12), half_ = clamp((high.x - low.x) / 2, 0.8f, 5), end_ = f.end, base_ = f.low;
        const int way = side_ == back ? moving : rampWay;
        const bool wasOpen = open_ >= 1, isNew = way_ != way || car_ != n.car;
        if (isNew) {
            if (way_ == fixed) native(Fact::Detach, thing_, true, false);
            way_ = way, car_ = n.car, set_ = 9, isSolid_ = -1, looks_ = flat_ = 0, isTold_ = false;
            native(Fact::Freeze, thing_, false);
            makeSolid(wasOpen);
        }
        open_ = clamp(open_ + n.seconds / unfoldTime, 0, 1);
        const bool isOpen = open_ >= 1;
        if (isOpen && !wasOpen) openSince_ = n.ms;
        if (isOpen) followRoad(n, f);
        const Pose p = poseOf(prop);
        if (way_ == fixed) {
            // Fixed again only when there is something new.
            if (!isOpen || !wasOpen || isNew || size(tilt_ - set_) > 0.006f) {
                native(Fact::Attach, thing_, n.car, -1, p.at, Vec{p.isTurned ? -p.pitch : p.pitch, 0, p.isTurned ? pi : 0}, false, false, isOpen, false, 2);
                set_ = tilt_;
            }
        } else {
            const Vec car = native<Vec>(Fact::Rotation, n.car, 2);
            const bool isRound = p.isTurned == (side_ == front); // against the vehicle
            setPlace(thing_, f.world(p.at));
            // Up at the lip is up at the front for the ramp at the front, and down at the front for the one at the back.
            const float pitch = side_ == front ? car.x + p.pitch : car.x - p.pitch;
            turn(thing_, isRound ? Vec{-pitch, -car.y, turned(car.z + pi)} : Vec{pitch, car.y, car.z}, n.velocity);
        }
        if (isOpen && !wasOpen) makeSolid(true);
        if (isNew || (isOpen && !wasOpen) || n.ms >= passAt_ || passesSeen_ != passesEnded) passAt_ = n.ms + 500, passesSeen_ = passesEnded, passOurs(n);
    }

    // Straight lines from above onto both ends: whether there is something solid, and which end is the high one.
    void lookAtIt(const Now& n) {
        if (isSolid_ >= 0 || looks_ > 20 || n.ms - openSince_ < 200 + 100 * static_cast<uint64_t>(looks_)) return;
        looks_++;
        const Frame f = frameOf(n);
        const auto heightAt = [&](float y, float& height) {
            Vec hit;
            Handle what;
            if (!lineHits(f.world({0, y, base_ + 4}), f.world({0, y, base_ - 0.5f}), 0x13, n.car, hit, &what) || !what || thingOf(what) != thingOf(thing_)) return false;
            height = f.own(hit).z;
            return true;
        };
        float near = 0, far = 0;
        if (!heightAt(end_ + 0.5f, near) || !heightAt(end_ + length_ - 0.5f, far)) {
            if (looks_ > 20) isSolid_ = 0, report("ramp: a line from above does not find it, collision off: ", "", native<bool>(Fact::CollisionIsOff, thing_));
            return;
        }
        isSolid_ = 1;
        report("ramp: solid, cm at the car: ", "", static_cast<int64_t>((near - base_) * 100)), report("ramp: cm at the lip: ", "", static_cast<int64_t>((far - base_) * 100));
        if (far < near + 0.15f || rampTurned) return;
        isBackwards[angle_] = !isBackwards[angle_], set_ = 9;
        report("ramp: the high end was away from us, turned round");
    }

    Contact* meet(Handle who) {
        Contact* free = nullptr;
        for (Contact& c : contacts_) {
            if (c.who == who) return nullptr;
            if (!c.who) free = &c;
        }
        return free;
    }

    // Those that are about to meet the ramp. One that sleeps has to wake up, or it would stand there like a wall.
    void hunt(const Now& n) {
        if (open_ < 1) return;
        const Frame f = frameOf(n);
        const float speed = n.velocity.dot(f.forward);
        if (side_ == front && speed < 3) return;
        static Near ahead_[8];
        const float reach = length_ + 3 + most(speed, 0.0f) * 0.12f;
        const int count = nearest(Kind::Car, f.world({0, end_ + reach / 2, 0}), reach / 2 + 4, ahead_, size(ahead_), [&](Thing t) { return t != n.carThing; });
        for (int i = 0; i < count; i++) {
            const Vec own = f.own(ahead_[i].place);
            if (size(own.x) > half_ + 0.9f || own.y < end_ || own.y > end_ + reach || size(own.z) > 2.5f) continue;
            const Handle h = handleOf(ahead_[i].thing);
            Contact* const c = h ? meet(h) : nullptr;
            if (!c) continue;
            const Vec v = velocityOf(h);
            const float closing = speed - v.dot(f.forward);
            if (closing < 2) continue;
            if (v.size() < 0.5f) native(Fact::Wake, h);
            *c = {.who = h, .from = ahead_[i].place, .left = {}, .since = n.ms, .leftAt = 0, .ownHeight = native<float>(Fact::HeightAbove, h, false), .ownUp = own.z, .closing = closing, .before = v.size(),
                  .highest = 0, .rise = 0, .after = 0, .touched = false, .rides = false, .flies = false};
        }
    }

    // It is on its way up: now is the time to look at it, and to help if that is wanted.
    void rise(const Now& n, Contact& c, const Vec& v) {
        c.rides = true, flat_ = 0;
        const Vec forward = n.carThing.forward(), right = n.carThing.right();
        if (rampForce > 0) {
            const float extra = c.closing * static_cast<float>(rampForce) / 100;
            setVelocity(c.who, v + (side_ == front ? forward : forward * -1.0f) * (extra * 0.3f) + Vec{0, 0, least(extra * 0.4f, 25.0f)});
        }
        const bool isBig = c.closing > 14;
        if ((rampSlow == 2 || (rampSlow == 1 && isBig)) && n.ms > slowAgain) {
            slowAgain = n.ms + (rampSlow == 2 ? 1500 : 5000);
            world::slow(0.28f, 1500);
            const float speed = n.velocity.size();
            if (rampCamera) world::watch(c.who, n.place + forward * (side_ == front ? 12 + speed * 0.35f : 6.0f) + right * (chance() > 0.5f ? 9.0f : -9.0f) + Vec{0, 0, 1.4f}, 1900);
        }
    }

    static void land(Contact& c, const Vec& at, uint64_t ms) {
        const float way = (at - c.left).flat(), air = static_cast<float>(ms - c.leftAt) / 1000;
        if (way >= 2000) return;
        const bool isBest = isRecord(bestFlight, way);
        isRecord(bestHeight, c.highest), isRecord(bestAir, air);
        if (isBest && way > 10) celebrate("New record", way, " m");
        else if (way > 30) celebrate("Flight", way, " m");
    }

    // What the hit was like, for the log.
    void note(const Contact& c) {
        if (notes_++ >= 8) return;
        char line[88];
        Text t(line);
        t << way_ + 1 << (side_ == front ? "" : " at the back") << (isSolid_ > 0 ? ", seen solid" : ", not seen solid") << ", closing ";
        t.tenths(c.closing) << ", its speed ", t.tenths(c.before) << " to ", t.tenths(c.after) << ", up ", t.tenths(c.rise) << " m/s ", t.tenths(c.highest) << " m";
        report("ramp hit, way ", line);
    }

    void judge(const Now& n) {
        const Frame f = n.car ? frameOf(n) : Frame{};
        for (Contact& c : contacts_) {
            if (!c.who) continue;
            if (!exists(c.who) || !thing_ || !n.car) { c.who = {}; continue; }
            const Vec at = placeOf(c.who), v = velocityOf(c.who), own = f.own(at);
            const bool isOver = size(own.x) < half_ + 0.6f && own.y > end_ - 1 && own.y < end_ + length_ + 1.5f;
            const float height = native<float>(Fact::HeightAbove, c.who, false) - c.ownHeight, age = static_cast<float>(n.ms - c.since) / 1000;
            // On the ramp the game may count from the ramp, so there it is also measured against us.
            const float lift = isOver ? most(height, own.z - c.ownUp) : height;
            if (isOver) c.touched = true;
            if (c.touched) c.highest = most(c.highest, lift), c.rise = most(c.rise, v.z), c.after = most(c.after, v.size());
            if (c.touched && !c.rides && lift > 0.35f && v.z > 0.5f) rise(n, c, v);
            if (c.rides && !c.flies && !isOver && height > 0.7f) c.flies = true, c.left = at, c.leftAt = n.ms, thrown++;
            const bool isDown = c.flies && height < 0.35f;
            if (!isDown && age < (c.flies ? 9 : c.touched ? 2.5f : 1.5f)) continue;
            if (isDown) land(c, at, n.ms);
            if (c.touched) note(c);
            // The fourth one in a row that stays on the road although we drove into it: say so.
            if (c.touched && !c.rides && c.closing > 6 && ++flat_ >= 4 && !isTold_) {
                isTold_ = true;
                if (isSolid_ == 0) problem("R1", "Ramp car", way_ == fixed ? "not solid. Try Ramp physics 2" : "not solid. Try another Angle");
                else problem("R2", "Ramp car", way_ == fixed ? "cars do not ride up. Try Ramp physics 2" : "cars do not ride up. Try another Angle");
            }
            c.who = {};
        }
    }

    int side_;
    Handle thing_ = {}, car_ = {};
    int angle_ = -1, way_ = -1;
    float open_ = 0;                                       // 0 folded up, 1 on the road
    float tilt_ = 0, set_ = 9;                             // follows the road; what it was when it was last fixed
    float length_ = 5, half_ = 1.5f, end_ = 2, base_ = 0;  // in the axes of its frame
    bool isComing_ = false, isTold_ = false;
    int looks_ = 0, flat_ = 0, notes_ = 0;                 // flat: how many in a row met it and stayed on the road
    uint64_t next_ = 0, openSince_ = 0, passAt_ = 0;
    int passesSeen_ = 0;
    int isSolid_ = -1;                                     // -1: not seen yet
    Contact contacts_[14] = {};
};
constinit Ramp both[] = {Ramp(front), Ramp(back)};

void Ramp::made(Handle h, int tag) { both[tag / 8].came(h, tag % 8); }

void takeBothAway() {
    for (Ramp& r : both) r.takeAway();
    maker::cancel(Ramp::made);
}

bool isOn() { return both[front].isOn() || both[back].isOn(); }

void frame(const Now& n) {
    for (Ramp& r : both) r.frame(n);
    if (!ramp || !n.car || n.inScene) return;
    showScore("In the air", static_cast<float>(thrown), "");
    if (recordOf(bestFlight) > 0) showScore("Best flight", recordOf(bestFlight), " m");
    if (recordOf(bestAir) > 0) showScore("Longest in the air", recordOf(bestAir), " s");
}

}

const Power rampPower = {"Ramp car", isOn, frame, [] {
                             ramp = 0;
                             takeBothAway();
                             for (Ramp& r : both) r.forget();
                             return true;
                         }};

void toys::rampChanged() {
    for (Ramp& r : both) r.setAnew();
    thrown = 0;
    if (ramp && !powers::now().car) say("Ramp car", "get into any vehicle");
}

static float& recordAt(int which) {
    constexpr int first = 16;
    return which < first ? saved().record[which] : saved().moreRecords[which - first];
}
bool toys::isRecord(Record which, float value) {
    float& best = recordAt(which);
    if (value <= best) return false;
    const Saving saving;
    best = value;
    return true;
}
float toys::recordOf(Record which) { return recordAt(which); }
void toys::clearRecords() {
    const Saving saving;
    for (float& r : saved().record) r = 0;
    for (float& r : saved().moreRecords) r = 0;
    say("Records", "start again");
}
void toys::tellRamp(int which, Text& out) {
    static constexpr const char* units[] = {" m", " m", " s", "", " m", "", "", "", " m", " points", " points", " points", " km/h", " waves", " km/h", " dollars", " at once", " dollars"};
    const float value = recordOf(static_cast<Record>(which));
    const bool isMeasured = units[which][0] && (units[which][1] == 'm' || units[which][1] == 's' || units[which][1] == 'k'); // the others are counted
    (isMeasured ? out.tenths(value) : out << static_cast<int>(value)) << units[which];
}

}
