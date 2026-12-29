// Everything on the vehicle that one can press, turn or open, for the one that the player sits in.
#include "cars.h"
#include "menu.h"

namespace chancla {

int cars::engineOff, cars::lights, cars::indicators, cars::alarm, cars::siren, cars::horn, cars::locked;
constexpr const char* const cars::lightNames[] = {"As usual", "Off", "On"};
constexpr const char* const cars::indicatorNames[] = {"Off", "Left", "Right", "Both"};

namespace {

using namespace cars;

Handle car;
uint32_t open;     // one bit for each door
int seat = -1;     // -1: at the wheel
uint64_t again;
bool wasEngineOff, wasHorn;

bool hasOne() {
    if (powers::now().car) return true;
    say("Vehicle", "sit in one first");
    return false;
}

void undo() {
    if (exists(car)) {
        if (wasEngineOff) native(Fact::CarEngine, car, true, true, false);
        if (lights) native(Fact::CarLights, car, 0);
        if (indicators) native(Fact::CarIndicator, car, false, false, false);
        if (alarm) native(Fact::CarAlarm, car, false);
        if (siren) native(Fact::CarSiren, car, false);
        if (wasHorn) native(Fact::CarHornStop, car);
        if (locked) native(Fact::CarLock, car, 1);
    }
    engineOff = lights = indicators = alarm = siren = horn = locked = 0, open = 0, seat = -1, wasEngineOff = wasHorn = false, car = {};
}

void frame(const Now& n) {
    if (car && car != n.car) return undo();
    if (!n.car || n.ms < again) return;
    car = n.car, again = n.ms + 400;
    if (engineOff) native(Fact::CarEngine, car, false, true, true), wasEngineOff = true;
    if (horn) native(Fact::CarHorn, car, 1500), wasHorn = true;
}

}

const Power controlsPower = {"Vehicle controls", [] { return engineOff || lights || indicators || alarm || siren || horn || locked || wasEngineOff || wasHorn || car; }, frame, [] { return undo(), true; }};

void cars::controlChanged() {
    const Now& n = powers::now();
    if (!hasOne()) return void(engineOff = lights = indicators = alarm = siren = horn = locked = 0);
    car = n.car, again = 0;
    if (!engineOff && wasEngineOff) native(Fact::CarEngine, car, true, false, false), wasEngineOff = false;
    if (!horn && wasHorn) native(Fact::CarHornStop, car), wasHorn = false;
    native(Fact::CarLights, car, lights);
    native(Fact::CarIndicator, car, (indicators & 1) != 0, (indicators & 2) != 0, false);
    native(Fact::CarAlarm, car, alarm != 0);
    native(Fact::CarSiren, car, siren != 0);
    native(Fact::CarLock, car, locked ? 2 : 1);
}

void cars::spinDoor(int which, int) {
    if (!hasOne()) return;
    const Handle now = powers::now().car;
    if (car != now) undo(), car = now;
    open ^= 1u << which;
    if (open >> which & 1) native(Fact::CarDoorOpen, now, which, false, false);
    else native(Fact::CarDoorShut, now, which, false);
}
void cars::tellDoor(int which, Text& out) { out << (powers::now().car == car && (open >> which & 1) ? "Open" : "Shut"); }
void cars::doorsOff() {
    if (!hasOne()) return;
    for (int i = 0; i < 6; i++) native(Fact::CarDoorOff, powers::now().car, i, false);
    say("Doors", "off");
}
void cars::windows() {
    static bool isDown;
    if (!hasOne()) return;
    const Handle now = powers::now().car;
    isDown = !isDown;
    if (isDown) native(Fact::CarWindowsDown, now);
    else for (int i = 0; i < 4; i++) native(Fact::CarWindowUp, now, i);
    say("Windows", isDown ? "down" : "up");
}
void cars::popTyres() {
    if (!hasOne()) return;
    const Handle now = powers::now().car;
    native(Fact::CarTyresBurst, now, true);
    for (int i = 0; i < 8; i++) native(Fact::CarTyrePop, now, i, false, 1000.0f);
    say("Tyres", "flat");
}
void cars::nextSeat() {
    const Now& n = powers::now();
    if (!hasOne()) return;
    const int seats = native<int>(Fact::CarSeats, n.carThing.model());
    int now = -1;
    for (int s = -1; s < least(seats, 16) - 1; s++)
        if (native<Handle>(Fact::CarSeat, n.car, s) == n.player) now = s;
    for (int k = 1; k < least(seats, 16); k++) {
        const int to = (now + 1 + k) % least(seats, 16) - 1;
        if (!native<bool>(Fact::CarSeatFree, n.car, to)) continue;
        native(Fact::SeatIn, n.player, n.car, to);
        return to < 0 ? say("Seat", "at the wheel") : say("Seat", to + 2);
    }
    say("Seat", "no other is free");
}

}
