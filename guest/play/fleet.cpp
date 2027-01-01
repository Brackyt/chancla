// The vehicles we brought: each one can still be reached, wherever it is.
#include "aim.h"
#include "cars.h"
#include "menu.h"

namespace chancla {

namespace {

constexpr int mostCars = 24;
struct Car {
    Handle h;
    uint64_t model;
    bool isLocked, isStrong, isStill, isOpen;
};
constinit Car fleet[mostCars] = {};
int count, chosen; // 0: all of them, or 1 + the place in the list
uint64_t shownUntil;

void forget(int i) {
    for (; i + 1 < count; i++) fleet[i] = fleet[i + 1];
    count--;
    if (chosen > count) chosen = 0;
}
void forgetLost() {
    for (int i = 0; i < count; i++)
        if (!exists(fleet[i].h)) forget(i--);
}
bool isAlone() { return chosen > 0 && chosen <= count; }
bool hasAny() {
    forgetLost();
    shownUntil = nowMs() + 6000;
    return count > 0 || (say("Spawned vehicles", "bring one first"), false);
}
Car& first() { return fleet[isAlone() ? chosen - 1 : count - 1]; } // the newest when all are meant
template <class Do> void each(Do what) {
    for (int i = count - 1; i >= 0; i--)
        if (!isAlone() || chosen == i + 1) what(fleet[i]);
}
const char* who() { return isAlone() || count == 1 ? cars::nameOf(first().model) : "All of them"; }
void tell(Text& out, bool Car::*what, const char* yes, const char* no) { out << (!count ? "-" : first().*what ? yes : no); }

void frame(const Now& n) {
    forgetLost();
    if (n.ms < shownUntil)
        each([](Car& c) { native(Fact::LightNow, placeOf(c.h) + Vec{0, 0, 2.2f}, 255, 150, 40, 5.0f, 9.0f); });
}

}

const Power fleetPower = {"Spawned vehicles", [] { return count > 0; }, frame, [] {
                              // They stay in the world, as they always did. Only what we hold is given back.
                              for (int i = 0; i < count; i++)
                                  if (exists(fleet[i].h)) {
                                      if (fleet[i].isStill) hold(fleet[i].h, false);
                                      if (fleet[i].isStrong) native(Fact::SetInvincible, fleet[i].h, false);
                                  }
                              return count = chosen = 0, true;
                          }};

void cars::addToFleet(Handle car) {
    forgetLost();
    if (count == mostCars) forget(0); // it stays, only the list is full
    fleet[count++] = {car, thingOf(car).model(), false, false, false, false};
}

bool cars::isMadeStrong(Handle car) {
    for (int i = 0; i < count; i++)
        if (fleet[i].h == car) return fleet[i].isStrong;
    return false;
}

void cars::spinCar(int, int by) {
    if (hasAny()) chosen = (chosen + by + count + 1) % (count + 1);
}
void cars::tellCar(int, Text& out) {
    if (!count) return void(out << "none yet");
    if (!isAlone()) return void(out << "All, " << count);
    out << cars::nameOf(first().model) << ", " << chosen << " of " << count;
}
void cars::chooseCar() {
    const Now& n = powers::now();
    forgetLost();
    const Handle h = lookedAt(n, Kind::Car, 120);
    if (!h) return say("Spawned vehicles", "look at one");
    int i = 0;
    while (i < count && fleet[i].h != h) i++;
    if (i == count) keep(h), addToFleet(h), i = count - 1;
    chosen = i + 1, shownUntil = n.ms + 6000;
    say(nameOf(fleet[i].model), "chosen");
}
void cars::bringHere() {
    if (!hasAny()) return;
    const Now& n = powers::now();
    int i = 0;
    each([&](Car& c) {
        if (c.h == n.car) return;
        Vec to = n.place + ahead(n.heading) * (8 + static_cast<float>(i / 3) * 7) + beside(n.heading) * (static_cast<float>((i % 3 + 1) / 2) * (i % 3 == 1 ? 3.5f : -3.5f));
        float ground;
        to.z = (surfaceBelow(to + Vec{0, 0, 3}, ground) ? ground : n.place.z - 1) + 0.9f;
        setPlace(c.h, to), turn(c.h, {0, 0, n.heading}, {});
        native(Fact::CarGround, c.h, 1, 0, 0);
        i++;
    });
    say(who(), i ? "here" : "you sit in it");
}
void cars::getIn() {
    if (!hasAny()) return;
    Car& c = first();
    if (c.h == powers::now().car) return say(nameOf(c.model), "you are in already");
    if (native<Handle>(Fact::CarSeat, c.h, -1)) return say(nameOf(c.model), "somebody drives it");
    if (c.isStill) hold(c.h, false), c.isStill = false;
    sitIn(c.h);
    say(nameOf(c.model), "you are in");
}
void cars::repairIt() {
    if (!hasAny()) return;
    each([](Car& c) {
        repair(c.h);
        if (c.isStrong) native(Fact::SetInvincible, c.h, true);
    });
    say(who(), "like new");
}
void cars::blowUp() {
    if (!hasAny()) return;
    const Handle mine = powers::now().car;
    int left = 0;
    each([&](Car& c) {
        if (c.h == mine) return void(left++);
        if (c.isStrong) native(Fact::SetInvincible, c.h, false), c.isStrong = false;
        native(Fact::CarExplode, c.h, true, false, Handle{});
    });
    say(who(), left && isAlone() ? "you sit in it" : "boom");
}
void cars::removeIt() {
    if (!hasAny()) return;
    say(who(), "gone");
    if (isAlone()) return remove(fleet[chosen - 1].h), forget(chosen - 1);
    removeFleet();
}
void cars::removeFleet() {
    for (int i = 0; i < count; i++) remove(fleet[i].h);
    count = chosen = 0;
}

void cars::spinLock(int, int) {
    if (!hasAny()) return;
    constexpr int open = 1, shut = 2;
    const bool on = !first().isLocked;
    each([&](Car& c) { native(Fact::CarLock, c.h, on ? shut : open), c.isLocked = on; });
}
void cars::tellLock(int, Text& out) { tell(out, &Car::isLocked, "Locked", "Open"); }
void cars::spinStrong(int, int) {
    if (!hasAny()) return;
    const bool on = !first().isStrong;
    each([&](Car& c) { native(Fact::SetInvincible, c.h, on), native(Fact::CarDents, c.h, !on), native(Fact::CarBreak, c.h, !on), c.isStrong = on; });
}
void cars::tellStrong(int, Text& out) { tell(out, &Car::isStrong, "On", "Off"); }
void cars::spinStill(int, int) {
    if (!hasAny()) return;
    const bool on = !first().isStill;
    each([&](Car& c) { hold(c.h, on), c.isStill = on; });
}
void cars::tellStill(int, Text& out) { tell(out, &Car::isStill, "On", "Off"); }
void cars::spinDoors(int, int) {
    if (!hasAny()) return;
    const bool on = !first().isOpen;
    each([&](Car& c) {
        for (int d = 0; d < 6; d++) on ? native(Fact::CarDoorOpen, c.h, d, false, false) : native(Fact::CarDoorShut, c.h, d, false);
        c.isOpen = on;
    });
}
void cars::tellDoors(int, Text& out) { tell(out, &Car::isOpen, "Open", "Shut"); }

}
