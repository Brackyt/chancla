// Vehicles with drivers that go where the player goes, and the police as friends. They really drive, with the order that the
// game gives when one of the two follows the other: a chase, as the police do it, only that nobody rams. Each one follows
// the driver in front of it. Where a chase does not work they escort, and where that does not work they are sent to a place.
#include "cars.h"
#include "cast.h"
#include "menu.h"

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
    Handle front;  // the vehicle it was told to follow
    Vec ordered;   // where it was when it was told the last time
    float distance, pace; // that it was told to keep
    uint64_t toldAt, askedAt, offSince; // offSince: the driver is not at the wheel
    int number, tries; // of the car; how often a driver was asked for
    bool isPolice, wantsDriver, needsPlace;
    Handle after;           // the person it chases
    bool noChase, isRacing;
};
constinit Escort escorts[most_] = {};
int count, onTheWay;
Handle leader; // the vehicle of the player that they follow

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

void forget(int i) {
    for (; i + 1 < count; i++) escorts[i] = escorts[i + 1];
    count--;
}
void letGo(int i) {
    Escort& e = escorts[i];
    sendOff(e.driver);
    if (e.car != powers::now().car) sendOff(e.car);
    forget(i);
}

void cameDriver(Handle h, int tag) {
    Escort* e = nullptr;
    for (int i = 0; i < count; i++)
        if (escorts[i].number == tag) e = &escorts[i];
    if (!h) { // once more, and then the car goes too
        if (e && !e->driver) e->tries < 2 ? void(e->wantsDriver = true) : letGo(static_cast<int>(e - escorts));
        return;
    }
    if (!e || !exists(e->car)) return remove(h);
    keep(h);
    if (!e->driver) {
        e->driver = h;
        native(Fact::SeatIn, h, e->car, -1);
        native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true), cars::skilled(h);
        native(Fact::CarEngine, e->car, true, true, false), native(Fact::CarTopSpeed, e->car, 15.0f); // so that they can keep up
        if (e->isPolice) native(Fact::CarSiren, e->car, true);
        return;
    }
    // Whoever comes along in a police truck gets out and fights for the player.
    native(Fact::SeatIn, h, e->car, 0);
    cast::enlist(h, smg, true);
}

void cameCar(Handle h, int tag) {
    onTheWay = most(0, onTheWay - 1);
    if (!h) return;
    if (count == most_) return remove(h);
    const bool isPolice = tag == 99;
    static constexpr uint64_t looks[] = {guardLook_, bikerLook, bikerLook, soldierLook, guardLook_};
    native(Fact::CarGround, h, 1, 0, 0);
    if (tag == 0) paint(h, 3, 12); // black
    Escort& e = escorts[count++];
    e = {};
    e.car = h, e.look = isPolice ? swatLook : looks[tag % size(looks)], e.since = nowMs(), e.isPolice = isPolice, e.wantsDriver = true, e.number = static_cast<int>(thingOf(h).id() & 0xffffff);
}

void send(const char* name, int many, bool isPolice) {
    const Now& n = powers::now();
    for (int i = 0; i < many; i++) {
        if (count + onTheWay >= most_) return say(name, i ? "that is all there is room for" : "no room for more");
        const float back = 11 + static_cast<float>(count + onTheWay) * 9;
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
        onTheWay++;
    }
    say(name, "coming");
}

constexpr int usual = 3; // of the ways to look for a road
void comeBack(const Now& n, int i) { // lost on the way
    Escort& e = escorts[i];
    Vec to = n.place - ahead(n.heading) * (32 + 10 * static_cast<float>(i));
    float ground;
    e.next = n.ms + 1500;
    if (!surfaceBelow(to + Vec{0, 0, 4}, ground) || n.place.z - ground > 40) return; // not while the player flies
    to.z = ground + 1, e.toldAt = 0;
    setPlace(e.car, to), turn(e.car, {0, 0, n.heading}, n.car ? n.velocity : Vec{});
}

constexpr float fastest = 50;
// The nearest one before it that is where it should be. Who got stuck is passed.
Handle inFront(const Now& n, int i) {
    const float mine = (placeOf(escorts[i].car) - n.place).size();
    for (int k = i - 1; k >= 0; k--) {
        const Escort& f = escorts[k];
        if (!f.driver || f.offSince || f.car == n.car || !exists(f.car)) continue;
        const float its = (placeOf(f.car) - n.place).size();
        if (its < mine + 6 && its < 35 + 30 * static_cast<float>(k)) return f.car;
    }
    return n.car;
}

void race(Escort& e, bool on) { // among those who race, nobody holds back for the others
    if (e.isRacing != on) e.isRacing = on, native(Fact::CarRacing, e.car, on);
}
bool stands(const Now& n, const Escort& e) { return e.toldAt && n.ms - e.toldAt > 2500 && (e.ordered - placeOf(e.car)).size() < 4; }
// true: it is on its way like that
bool chase(const Now& n, Escort& e, const Vec& at) {
    if (e.noChase || !known(Fact::DriveChase)) return false;
    Handle whom = n.player;
    for (int i = 0; i < count; i++)
        if (escorts[i].car == e.front) whom = escorts[i].driver;
    const Vec its = e.front == n.car ? n.velocity : velocityOf(e.front);
    const float gap = (at - placeOf(e.front)).size(), pace = its.size(), mine = velocityOf(e.car).size(), room = clamp(7 + pace * 0.22f, 7, 16);
    if (!e.toldAt || !(whom == e.after)) {
        constexpr int followsClosely = 0x51b7b; // the game's own, for the other one of the two behind the player
        native(Fact::DriveChase, e.driver, whom, followsClosely), native(Fact::ChaseRoom, e.driver, room), native(Fact::ChaseStart, e.car, 2500, 30.0f);
        e.after = whom, e.toldAt = n.ms, e.distance = room, e.ordered = at, e.askedAt = n.ms + 300;
        return true;
    }
    if (n.ms < e.askedAt) return true;
    e.askedAt = n.ms + 300;
    if (size(e.distance - room) > 1.5f) e.distance = room, native(Fact::ChaseRoom, e.driver, room);
    if (mine > 7 && pace > 7) race(e, true);
    else if (mine < 4 || pace < 4) race(e, false);
    if (n.ms - e.toldAt > 3000 && n.velocity.size() > 5 && gap > room + 12 && (e.ordered - at).size() < 4) {
        report("convoy: a chase does not work, they escort instead");
        for (int i = 0; i < count; i++) { // and those who stand behind it waiting
            Escort& o = escorts[i];
            if (!o.driver || o.noChase || !stands(n, o)) continue;
            o.noChase = true, o.toldAt = 0, race(o, false), native(Fact::TasksStop, o.driver, 0, 0, 1, 1, 0);
        }
    }
    return true;
}

void drive(const Now& n, int i) {
    Escort& e = escorts[i];
    const Vec at = placeOf(e.car);
    const float far = (at - n.place).size();
    if (far > 190 && n.ms > e.next) return comeBack(n, i);
    if (!n.car) {
        if (n.ms > e.next && far > 28 + 8 * static_cast<float>(i)) e.next = n.ms + 1500, native(Fact::DriveTo, e.driver, e.car, n.place, 10.0f, cars::drivesFast, usual, 14.0f + 7 * static_cast<float>(i), 20.0f + 7 * static_cast<float>(i), 0, 0);
        return;
    }
    if (e.car == n.car) { // the player rides along, so this one goes where it likes, and the others follow it
        race(e, false);
        if (!e.toldAt) e.toldAt = n.ms, native(Fact::DriveAround, e.driver, e.car, 30.0f, cars::drivesFast, 0);
        return;
    }
    const Handle front = inFront(n, i);
    if (!(front == e.front) && (!e.toldAt || n.ms - e.toldAt > 1500)) e.front = front, e.toldAt = 0;
    if (!exists(e.front)) e.front = n.car, e.toldAt = 0;
    if (chase(n, e, at)) return;
    const Vec to = placeOf(e.front), its = e.front == n.car ? n.velocity : velocityOf(e.front);
    const float gap = (at - to).size(), pace = its.size();
    // More room between them when it goes faster. A new order only when that changed a lot.
    const float room = clamp(9 + pace * 0.3f, 9, 20);
    if (!e.needsPlace && known(Fact::DriveEscort)) {
        constexpr int behindIt = -1;
        if (!e.toldAt || (size(e.distance - room) > 4 && n.ms - e.toldAt > 4000)) {
            native(Fact::DriveEscort, e.driver, e.car, e.front, behindIt, fastest, cars::drivesFast, room);
            e.toldAt = n.ms, e.distance = room, e.pace = fastest, e.askedAt = 0, e.ordered = at;
        } else if (n.ms - e.toldAt > 3000 && n.velocity.size() > 6 && gap > room + 25 && (e.ordered - at).size() < 4) {
            report("convoy: escorting does not work, sent to a place instead");
            for (int k = 0; k < count; k++)
                if (escorts[k].noChase == e.noChase && stands(n, escorts[k])) escorts[k].needsPlace = true;
        }
    } else if (n.ms > e.next && gap > room) {
        e.next = n.ms + 1200, e.pace = fastest;
        native(Fact::DriveTo, e.driver, e.car, to - its.unit() * room + its * clamp((gap - room) / 40, 0, 1.5f), fastest, cars::drivesFast, usual, 6.0f, 10.0f, 0, 0);
    }
    if (n.ms < e.askedAt) return;
    e.askedAt = n.ms + 300;
    const float late = gap - room, want = clamp(pace + (late > 0 ? least(late * 0.5f, 12.0f) : late), 0, fastest);
    if (size(want - e.pace) > 1.5f || (want == 0 && e.pace > 0)) e.pace = want, native(Fact::DriveSpeed, e.driver, want); // not for every little bit
}

void frame(const Now& n) {
    chaseOff(n.ms);
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        if (!exists(e.car) || (e.driver && (!exists(e.driver) || native<bool>(Fact::IsDead, e.driver, true)))) {
            // What is left of it belongs to the street.
            if (exists(e.driver) && !native<bool>(Fact::IsDead, e.driver, true)) native(Fact::Wander, e.driver, -1000.0f, 0);
            forget(i--);
            continue;
        }
        if (e.wantsDriver && n.ms - e.since > 250) {
            e.wantsDriver = false, e.since = n.ms;
            const bool isFirst = e.tries++ == 0;
            const Vec by = placeOf(e.car) + Vec{0, 0, 2};
            maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = e.number, .done = cameDriver});
            if (e.isPolice && isFirst) maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = e.number, .done = cameDriver});
        }
    }
    if (n.car != leader) { // got in, out, or into another one
        leader = n.car;
        for (int i = 0; i < count; i++) {
            Escort& e = escorts[i];
            if (!e.driver) continue;
            constexpr int brakes = 1;
            native(Fact::TasksStop, e.driver, 0, 0, 1, 1, 0); // or they would drive on to where they were sent last
            if (!n.car) native(Fact::DriveBrake, e.driver, e.car, brakes, 2500);
            race(e, false), e.toldAt = 0, e.next = n.ms + (n.car ? 0 : 2500);
        }
    }
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        if (!e.driver) continue;
        if (native<Handle>(Fact::CarSeat, e.car, -1) == e.driver) {
            e.offSince = 0, drive(n, i);
        } else if (!e.offSince) {
            e.offSince = n.ms;
        } else if (n.ms - e.offSince > 4000) { // the player took the wheel, or somebody pulled them out
            sendOff(e.driver), forget(i--);
        }
    }
}

bool stop() {
    maker::cancel(cameCar), maker::cancel(cameDriver), onTheWay = 0;
    for (int left = 3; count && left > 0; left--) letGo(count - 1);
    if (!count) leader = {}, cast::endEnlisted();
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
    const bool wasComing = onTheWay > 0;
    maker::cancel(cameCar), maker::cancel(cameDriver), onTheWay = 0;
    const bool hadMore = cast::endEnlisted(); // who rode along with the police
    if (!count && !hadMore && !wasComing) return say("Convoy", "nobody is here");
    while (count) letGo(count - 1);
    leader = {};
    say("Convoy", "gone");
}
bool cars::isEscort(Handle person) {
    for (int i = 0; i < count; i++)
        if (escorts[i].driver == person) return true;
    return false;
}

}
