#include "cars.h"
#include "catalog.h"

namespace chancla {

namespace {

using cars::sitIn;

// A vehicle that has just come: it gets its clothes and its driver, and both are looked at again a moment later.
struct Arrival {
    Handle car;
    uint64_t since;
    SavedCar as;
    bool isDressed, wantsDriver, isVaried;
    int looks;
};
constinit Arrival arrivals[4] = {};
constinit Handle lastMade, leftBehind;

// What was ordered, until it is there. Each one keeps its own clothes, as two may be on their way at once.
struct Request {
    bool isTaken, isDressed, isInside, isVaried; // varied: has its look from the game, which our colours and parts would spoil
    SavedCar as;
    Vec speed; // of the vehicle one comes from
};
constinit Request requests[6] = {};

void arrived(Handle car, int which) {
    Request& r = requests[which];
    r.isTaken = false;
    if (!car) return; // the maker has told why
    const Now& n = powers::now();
    const Handle before = n.car;
    if (option::of(option::spawnReplace)) {
        if (lastMade && lastMade != n.car && exists(lastMade)) remove(lastMade);
        leftBehind = r.isInside ? before : Handle();
    }
    lastMade = car;
    cars::addToFleet(car);
    native(Fact::CarGround, car, 1, 0, 0);
    native(Fact::CarTopSpeed, car, 0.0f);
    Arrival* a = &arrivals[0];
    for (Arrival& other : arrivals)
        if (!other.car || other.since < a->since) a = &other;
    *a = {car, n.ms, {}, r.isDressed, r.isInside, r.isVaried, 0};
    if (r.isDressed) a->as = r.as, cars::dress(car, r.as);
    else if (r.isVaried) cars::tellVariations(car);
    else if (const int colour = option::of(option::spawnColour)) cars::paint(car, 3, colour - 1);
    if (!r.isInside) return;
    sitIn(car);
    // Coming from a moving vehicle, the new one goes on just as fast.
    if (before && r.speed.size() > 5) setVelocity(car, r.speed);
}

void lookAgain(const Now& n, Arrival& a) {
    if (!a.car) return;
    if (!exists(a.car)) return void(a.car = {});
    const uint64_t age = n.ms - a.since;
    if (a.looks == 0 && age > 450) {
        a.looks++;
        if (a.wantsDriver && n.car != a.car && a.car == lastMade) sitIn(a.car);
        if (option::of(option::spawnMaxed) && !a.isVaried && n.car == a.car) cars::fullyTuned();
    } else if (a.looks == 1 && age > 1700) {
        if (a.isDressed) cars::dress(a.car, a.as); // what the game dropped the first time
        a.car = {};
    }
}

void frame(const Now& n) {
    if (leftBehind && n.car != leftBehind) {
        if (exists(leftBehind)) remove(leftBehind);
        leftBehind = {};
    }
    for (Arrival& a : arrivals) lookAgain(n, a);
}

bool isOn() {
    for (const Arrival& a : arrivals)
        if (a.car) return true;
    return static_cast<bool>(leftBehind);
}
bool stop() {
    maker::cancel(arrived);
    for (Arrival& a : arrivals) a.car = {};
    for (Request& r : requests) r.isTaken = false;
    leftBehind = {};
    return true;
}

}

const Power garagePower = {"Garage", isOn, frame, stop};

void cars::sitIn(Handle car) {
    constexpr int staysInSeat = 0x33, driver = -1;
    const Handle me = powers::now().player;
    if (!exists(me) || !exists(car)) return;
    native(Fact::PersonFlag, me, staysInSeat, false);
    native(Fact::SeatIn, me, car, driver);
    native(Fact::CarEngine, car, true, true, false);
}

const char* cars::nameOf(uint64_t model) {
    const int row = vehicles.find(model);
    return row < 0 ? "Vehicle" : vehicles.name(row);
}

bool cars::bring(uint64_t model, const SavedCar* dressed, const char* name, bool isInside, const CarLook* look) {
    int which = 0;
    while (which < size(requests) && requests[which].isTaken) which++;
    if (which == size(requests)) return say(name, "too many are on their way"), false;
    const Now& n = powers::now();
    const int row = vehicles.find(model);
    const uint16_t group = row < 0 ? 0 : vehicles.rows[row].group;
    constexpr uint16_t truck = 10, boat = 13, plane = 14, helicopter = 15, trailer = 19, train = 20;
    const bool isLong = group == truck || group == plane || group == helicopter || group == boat || group == trailer || group == train;
    const bool inside = (isInside || option::of(option::spawnInside)) && group != trailer;
    const float ahead_ = isLong ? 14 : n.car ? 9 : 6;
    Vec to = n.place + ahead(n.heading) * (inside && n.car ? ahead_ + 2 : ahead_);
    float ground;
    if (surfaceBelow(to + Vec{0, 0, 3}, ground) && size(ground - to.z) < 8) to.z = ground;
    else to.z -= n.car ? 0.5f : 0.9f;
    if (option::of(option::spawnAir) && (group == plane || group == helicopter)) to.z += 100;
    Request& r = requests[which];
    r.isDressed = dressed != nullptr, r.isVaried = look != nullptr, r.isInside = inside, r.speed = n.car ? n.velocity : Vec{};
    if (dressed) r.as = *dressed;
    say(name, "coming");
    if (maker::add({.kind = Kind::Car, .model = model, .place = to, .heading = n.heading, .tag = which, .done = arrived, .look = look})) return r.isTaken = true;
    say(name, maker::lastProblem());
    return false;
}

void cars::useVehicle(int row) { bring(vehicles.rows[row].key, nullptr, vehicles.name(row)); }

void cars::removeLast() {
    const bool isMine = lastMade && lastMade == powers::now().car;
    if (!lastMade || !exists(lastMade)) return say("Last vehicle", "none is there");
    if (isMine) return say("Last vehicle", "you sit in it");
    remove(lastMade);
    lastMade = {};
    say("Last vehicle", "gone");
}

void cars::removeCurrent() {
    const Now& n = powers::now();
    if (!n.car) return say("This vehicle", "you are on foot");
    setPlace(n.player, n.place + beside(n.heading) * -3);
    leftBehind = n.car;
    say("This vehicle", "gone");
}

void cars::walkToLast() {
    const Handle car = lastMade && exists(lastMade) ? lastMade : native<Handle>(Fact::CarLast);
    if (!exists(car)) return say("Last vehicle", "none is there");
    sitIn(car);
    say("Last vehicle", "you are in");
}

void cars::store(int slot) {
    const Now& n = powers::now();
    if (!n.car) return say("Save", "sit in the vehicle first");
    const Saving saving;
    SavedCar& car = saved().car[slot];
    if (!copyCar(n.car, car)) return say("Save", "its parts cannot be read");
    say(nameOf(car.model), "saved");
}

void cars::fetch(int slot) {
    const SavedCar& car = saved().car[slot];
    if (!car.model) return store(slot);
    bring(car.model, &car, nameOf(car.model));
}

void cars::tellStored(int slot, Text& out) {
    const SavedCar& car = saved().car[slot];
    car.model ? out << nameOf(car.model) : out << "Free";
}

constexpr Catalog vehicles = {"All vehicles", tables::vehicleRows, size(tables::vehicleRows), tables::vehicleGroups, size(tables::vehicleGroups), tables::vehicleMakes,
                              size(tables::vehicleMakes), Icon::Car, 0, "Bring it", cars::useVehicle};

}
