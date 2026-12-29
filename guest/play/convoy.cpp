// Vehicles with drivers that go where the player goes, and the police as friends.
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
    Vec ordered; // where it was when it was told the last time
    bool isPolice, wantsDriver, needsPlace, isDone;
};
constinit Escort escorts[most_] = {};
int count;

void letGo(int i) {
    Escort& e = escorts[i];
    if (exists(e.driver)) remove(e.driver);
    if (exists(e.car) && e.car != powers::now().car) remove(e.car);
    for (; i + 1 < count; i++) escorts[i] = escorts[i + 1];
    count--;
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
    cast::enlist(h, smg);
}

void cameCar(Handle h, int tag) {
    if (!h) return;
    if (count == most_) return remove(h);
    const bool isPolice = tag == 99;
    static constexpr uint64_t looks[] = {guardLook_, bikerLook, bikerLook, soldierLook, guardLook_};
    native(Fact::CarGround, h, 1, 0, 0);
    if (tag == 0) paint(h, 3, 12); // black
    escorts[count++] = {h, {}, isPolice ? swatLook : looks[tag % size(looks)], 0, nowMs(), {}, isPolice, true, false, false};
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

void drive(const Now& n, int i) {
    Escort& e = escorts[i];
    if (n.ms < e.next) return;
    const Vec at = placeOf(e.car), behind = n.place - ahead(n.heading) * (10 + 8 * static_cast<float>(i));
    const float far = (at - n.place).size();
    e.next = n.ms + 1500;
    if (far > 170) { // lost on the way
        Vec to = n.place - ahead(n.heading) * (30 + 9 * static_cast<float>(i));
        float ground;
        if (!surfaceBelow(to + Vec{0, 0, 4}, ground)) return;
        to.z = ground + 1;
        setPlace(e.car, to), turn(e.car, {0, 0, n.heading}, n.car ? n.velocity : Vec{});
        e.ordered = {};
        return;
    }
    constexpr int style = 0x10003c, behindMe = -1;
    const float speed = n.car ? n.velocity.size() : 0;
    if (n.car && known(Fact::DriveEscort) && !e.needsPlace) {
        // The game keeps the distance by itself, when it does. It is told once, and looked after.
        if (e.ordered.x == 0) native(Fact::DriveEscort, e.driver, e.car, n.car, behindMe, 45.0f, style, 7.0f + 2 * static_cast<float>(i)), e.ordered = at, e.next = n.ms + 3000;
        else if (speed > 6 && far > 30 && (e.ordered - at).size() < 3) e.needsPlace = true, report("convoy: escorting does not work, sent to a place instead");
        else e.ordered = at;
        return;
    }
    if (far < 14 + 8 * static_cast<float>(i)) return;
    native(Fact::DriveTo, e.driver, e.car, behind + (n.car ? n.velocity * 1.6f : Vec{}), clamp(speed + 8 + far * 0.15f, 10, 45), style, 1, 6.0f, 10.0f, 0, 0);
}

void frame(const Now& n) {
    static bool wasDriving;
    for (int i = 0; i < count; i++) {
        Escort& e = escorts[i];
        if (!exists(e.car) || (e.driver && (!exists(e.driver) || native<bool>(Fact::IsDead, e.driver, true)))) {
            // What is left of it belongs to the street.
            if (exists(e.driver) && !native<bool>(Fact::IsDead, e.driver, true)) native(Fact::Wander, e.driver, -1000.0f, 0);
            for (int k = i; k + 1 < count; k++) escorts[k] = escorts[k + 1];
            count--, i--;
            continue;
        }
        if (e.wantsDriver && n.ms - e.since > 250) {
            e.wantsDriver = false;
            const int tag = static_cast<int>(thingOf(e.car).id() & 0xffffff);
            const Vec by = placeOf(e.car) + Vec{0, 0, 2};
            maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = tag, .done = cameDriver});
            if (e.isPolice) maker::add({.kind = Kind::Person, .model = e.look, .place = by, .heading = n.heading, .tag = tag, .done = cameDriver});
        }
        if (static_cast<bool>(n.car) != wasDriving) e.ordered = {}, e.next = 0;
        if (e.driver) drive(n, i);
    }
    wasDriving = static_cast<bool>(n.car);
}

bool stop() {
    maker::cancel(cameCar), maker::cancel(cameDriver);
    for (int left = 3; count && left > 0; left--) letGo(count - 1);
    return count == 0;
}

}

const Power convoyPower = {"Convoy", [] { return count > 0; }, frame, stop};

void cars::callConvoy() {
    if (convoyKind == 4 && !powers::now().car) return say("Convoy", "sit in a vehicle first");
    send("Convoy", convoySize, false);
}
void cars::callPolice() { send("Police", 2, true); }
void cars::endConvoy() {
    if (!count) return say("Convoy", "nobody is here");
    while (count) letGo(count - 1);
    say("Convoy", "gone");
}
bool cars::isEscort(Handle person) {
    for (int i = 0; i < count; i++)
        if (escorts[i].driver == person) return true;
    return false;
}

}
