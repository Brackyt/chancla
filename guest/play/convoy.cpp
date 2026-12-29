// Vehicles with drivers that go where the player goes, and the police as friends. On the road they are led on exactly the
// way of the player, as fast and with room between: the game's own order to escort was slow, and pushed when it came close.
#include "cars.h"
#include "cast.h"
#include "menu.h"
#include "trail.h"

namespace chancla {

int cars::convoyKind, cars::convoySize = 3;
constexpr const char* const cars::convoyNames[] = {"Black SUVs", "Super cars", "Motorcycles", "Army", "Like mine"};

namespace {

using namespace cars;

constexpr uint64_t suv = 0xeaa63c6e490a96d5, policeTruck = 0x0bb9fdefc4bde3db;
constexpr uint64_t superCars[] = {0xa7f6af9f0637077c, 0x541613f9417c82ba, 0x98616824b640027a, 0xe2db600c92ac9f01}, bikes[] = {0x736d06980a834213, 0x074c429dde950bc5, 0xbbe573f0b7da49a8},
                   army[] = {0x4f973e5e23201eb3, 0x4f0a932de35a0e73};
constexpr uint64_t guardLook_ = 0x416be529f9324d33, bikerLook = 0x4c526f3bba2d8444, soldierLook = 0x3fdca8bfd9f800ae, swatLook = 0xf3de794c9bfd8990;
constexpr uint32_t smg = 0x78f78bad;
constexpr int most_ = 6;

struct Escort {
    Handle car, driver;
    uint64_t look, next, since;
    bool isPolice, wantsDriver, isLed;
    Wagon wagon;
    uint64_t lateSince; // it should be on the way already, and is not
};
constinit Escort escorts[most_] = {};
int count;
constinit Trail trail = {};
Handle leader; // the vehicle of the player that they follow
uint64_t leftAt;

// Whoever has to go away and is still there gets asked again.
Handle leaving[3 * most_];
int leavingCount;
uint64_t leavingSince;
void sendOff(Handle h) {
    if (!exists(h)) return;
    remove(h);
    if (leavingCount < size(leaving)) leaving[leavingCount++] = h, leavingSince = nowMs();
}
void chaseOff(uint64_t ms) {
    for (int i = 0; i < leavingCount; i++) {
        const Handle h = leaving[i];
        if (exists(h) && ms - leavingSince < 3000) {
            remove(h);
            continue;
        }
        if (exists(h)) report("convoy: somebody did not go away");
        leaving[i--] = leaving[--leavingCount];
    }
}

void setFree(Escort& e) {
    if (!e.isLed) return;
    e.isLed = false;
    if (exists(e.car)) protect(e.car, false), native(Fact::PassEnd, e.car);
}
void setAllFree() {
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        if (e.driver && exists(e.driver)) native(Fact::TasksStop, e.driver, 0, 0, 1, 1, 0); // or they would drive on to where they were sent last
        setFree(e), e.next = e.lateSince = 0;
    }
    if (leader && exists(leader)) native(Fact::PassEnd, leader);
    leader = {}, trail.clear();
}

void forget(int i) {
    for (; i + 1 < count; i++) escorts[i] = escorts[i + 1];
    count--;
}
void letGo(int i) {
    Escort& e = escorts[i];
    setFree(e);
    sendOff(e.driver);
    if (e.car != powers::now().car) sendOff(e.car);
    forget(i);
}

void cameDriver(Handle h, int tag) {
    if (!h) return;
    Escort* e = nullptr;
    for (int i = 0; i < count; i++)
        if (static_cast<int>(thingOf(escorts[i].car).id() & 0xffffff) == tag) e = &escorts[i];
    if (!e || !exists(e->car)) return remove(h);
    keep(h);
    if (!e->driver) {
        e->driver = h;
        native(Fact::SeatIn, h, e->car, -1);
        native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true), native(Fact::DriveSkill, h, 1.0f);
        native(Fact::CarEngine, e->car, true, true, false);
        if (e->isPolice) native(Fact::CarSiren, e->car, true);
        return;
    }
    // Whoever comes along in a police truck gets out and fights for the player.
    native(Fact::SeatIn, h, e->car, 0);
    cast::enlist(h, smg, true);
}

void cameCar(Handle h, int tag) {
    if (!h) return;
    if (count == most_) return remove(h);
    const bool isPolice = tag == 99;
    static constexpr uint64_t looks[] = {guardLook_, bikerLook, bikerLook, soldierLook, guardLook_};
    native(Fact::CarGround, h, 1, 0, 0);
    if (tag == 0) paint(h, 3, 12); // black
    Escort& e = escorts[count++];
    e = {};
    e.car = h, e.look = isPolice ? swatLook : looks[tag % size(looks)], e.since = nowMs(), e.isPolice = isPolice, e.wantsDriver = true;
}

void send(const char* name, int many, bool isPolice) {
    const Now& n = powers::now();
    for (int i = 0; i < many; i++) {
        if (count + maker::waiting() >= most_ + 1 || count == most_) return say(name, i ? "that is all there is room for" : "no room for more");
        const float back = 11 + static_cast<float>(count + i) * 9;
        Vec to = n.place - ahead(n.heading) * back;
        float ground;
        to.z = surfaceBelow(to + Vec{0, 0, 3}, ground) ? ground : n.place.z - 1;
        uint64_t model = suv;
        if (isPolice) model = policeTruck;
        else if (convoyKind == 1) model = superCars[i % size(superCars)];
        else if (convoyKind == 2) model = bikes[i % size(bikes)];
        else if (convoyKind == 3) model = army[i % size(army)];
        else if (convoyKind == 4) model = n.carThing.model();
        if (!maker::add({.kind = Kind::Car, .model = model, .place = to, .heading = n.heading, .tag = isPolice ? 99 : convoyKind, .done = cameCar})) return say(name, maker::lastProblem());
    }
    say(name, "coming");
}

// The road straight behind, as if the player had just come from there. So they are in their row from the first metre on.
void lookBack(const Now& n, const Vec& at, const Vec& forward) {
    constexpr int pieces = 32;
    constexpr float piece = 2.2f;
    static Vec road[pieces];
    int found = 0;
    Vec before = at;
    const Vec back = Vec{-forward.x, -forward.y, 0}.unit();
    for (; found < pieces; found++) {
        Vec p = before + back * piece, hit;
        float ground;
        if (!surfaceBelow(p + Vec{0, 0, 1.5f}, ground) || size(ground - before.z) > 0.8f) break;
        p.z = ground;
        if (lineHits(before + Vec{0, 0, 1}, p + Vec{0, 0, 1}, 1, n.car, hit)) break;
        road[found] = before = p;
    }
    while (found) trail.remember(road[--found], 0, false, forward);
}

void orderTo(const Now& n, Escort& e, const Vec& to, float speed) {
    if (n.ms < e.next) return;
    constexpr int style = 0x1c023c; // round whatever is in the way, on any lane
    e.next = n.ms + 1000;
    native(Fact::DriveTo, e.driver, e.car, to, speed, style, 3, 4.0f, 6.0f, 0, 0);
}

// The player is on foot, or in something that no car can follow.
void waitNear(const Now& n, int i) {
    Escort& e = escorts[i];
    if (n.ms - leftAt < 1500) return setVelocity(e.car, velocityOf(e.car) * 0.92f); // first they stop
    const Vec at = placeOf(e.car);
    const float far = (at - n.place).size();
    if (far > 170) {
        Vec to = n.place - ahead(n.heading) * (30 + 9 * static_cast<float>(i));
        float ground;
        if (n.ms < e.next || !surfaceBelow(to + Vec{0, 0, 4}, ground)) return;
        to.z = ground + 1, e.next = n.ms + 1500;
        return setPlace(e.car, to), turn(e.car, {0, 0, n.heading}, {});
    }
    if (far > 28 + 8 * static_cast<float>(i)) return orderTo(n, e, n.place - (n.place - at).unit() * (12 + 7 * static_cast<float>(i)), n.car ? 40 : 14);
    if (far < 18 + 8 * static_cast<float>(i) && velocityOf(e.car).flat() > 1) setVelocity(e.car, velocityOf(e.car) * 0.9f);
}

void follow(const Now& n) {
    const Vec forward = n.carThing.forward(), at = n.carThing.place() + n.carThing.up() * n.carThing.low().z;
    const bool isElsewhere = trail.points() && (at - trail.last()).size() > 40; // travelled
    if (leader != n.car || isElsewhere) setAllFree(), leader = n.car;
    const float speed = n.velocity.dot(forward), lean = clamp(native<Vec>(Fact::Rotation, n.car, 2).y, -0.45f, 0.45f);
    if (!trail.points()) lookBack(n, at, forward);
    trail.remember(at, lean, speed < -0.5f, forward);
    if (n.gameSeconds <= 0) return;

    constexpr uint64_t joining = 900, patience = 3500;
    Trail::Reader path(trail, at, lean, forward);
    const float gap = clamp(4.5f + size(speed) * 0.2f, 4.5f, 13), pace = speed < 0 ? -n.velocity.size() : n.velocity.size();
    const float most_ = most(5.0f, n.velocity.size() * 0.35f) * n.gameSeconds;
    float place = -n.carThing.low().y;
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        const Thing t = thingOf(e.car);
        if (!t) continue;
        place += gap + t.high().y;
        const float wanted = place;
        place -= t.low().y;
        if (!e.driver) continue;
        if (e.isLed) {
            const float moved = clamp(wanted - e.wagon.behind, -most_, most_);
            e.wagon.behind += moved;
            lead(n, e.wagon, t, path, pace - moved / n.gameSeconds, joining);
            if (n.ms > e.next) { // so that the wheels turn and the driver looks where they go
                e.next = n.ms + 2000;
                native(Fact::DriveTo, e.driver, e.car, at + forward * 30, most(size(speed), 5.0f), 0x1c023c, 3, 4.0f, 6.0f, 0, 0);
            }
            continue;
        }
        if (trail.length() < wanted + 2) { // the way is not long enough yet, so they wait where they are
            e.lateSince = 0;
            continue;
        }
        const Vec to = path.at(wanted);
        const float off = (to - t.place()).size();
        if (!e.lateSince) e.lateSince = n.ms;
        if (off > 13 && n.ms - e.lateSince < patience) {
            orderTo(n, e, to + n.velocity * 1.2f, clamp(n.velocity.size() + 14, 14, 60));
            continue;
        }
        native(Fact::Wake, e.car), protect(e.car, true), native(Fact::PassThrough, n.car, e.car, false);
        e.isLed = true, e.lateSince = 0, e.next = 0;
        e.wagon = {e.car, wanted, t.place(), native<Vec>(Fact::Rotation, e.car, 2), off > 13 ? 0 : n.ms}; // too far: at once
    }
}

void frame(const Now& n) {
    chaseOff(n.ms);
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        if (!exists(e.car) || (e.driver && (!exists(e.driver) || native<bool>(Fact::IsDead, e.driver, true)))) {
            // What is left of it belongs to the street.
            setFree(e);
            if (exists(e.driver) && !native<bool>(Fact::IsDead, e.driver, true)) native(Fact::Wander, e.driver, -1000.0f, 0);
            forget(i--);
            continue;
        }
        if (e.wantsDriver && n.ms - e.since > 250) {
            e.wantsDriver = false;
            const int tag = static_cast<int>(thingOf(e.car).id() & 0xffffff);
            const Vec by = placeOf(e.car) + Vec{0, 0, 2};
            maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = tag, .done = cameDriver});
            if (e.isPolice) maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = tag, .done = cameDriver});
        }
    }
    constexpr int boat = 9;
    if (n.car && n.isDriving && n.carThing.carType() != boat) return follow(n);
    if (leader) setAllFree(), leftAt = n.ms;
    for (int i = 0; i < count; i++)
        if (escorts[i].driver) waitNear(n, i);
}

bool stop() {
    maker::cancel(cameCar), maker::cancel(cameDriver);
    for (int left = 3; count && left > 0; left--) letGo(count - 1);
    if (!count) setAllFree(), cast::endEnlisted();
    if (powers::isPlaying()) chaseOff(nowMs());
    return count == 0 && !leavingCount;
}

}

const Power convoyPower = {"Convoy", [] { return count > 0 || leavingCount > 0; }, frame, stop};

void cars::callConvoy() {
    if (convoyKind == 4 && !powers::now().car) return say("Convoy", "sit in a vehicle first");
    send("Convoy", convoySize, false);
}
void cars::callPolice() { send("Police", 2, true); }
void cars::endConvoy() {
    maker::cancel(cameCar), maker::cancel(cameDriver);
    const bool hadMore = cast::endEnlisted(); // who rode along with the police
    if (!count && !hadMore) return say("Convoy", "nobody is here");
    while (count) letGo(count - 1);
    setAllFree();
    say("Convoy", "gone");
}
bool cars::isEscort(Handle person) {
    for (int i = 0; i < count; i++)
        if (escorts[i].driver == person) return true;
    return false;
}

}
