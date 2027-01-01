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
// What the game made a vehicle of, 0 when it cannot be looked at.
static uint64_t makeOf(Handle car) {
    const Thing t = thingOf(car);
    const uint64_t make = t && known(Fact::CarSeating) ? routine<uint64_t(uint32_t)>(Fact::CarSeating)(t.id()) : 0;
    return isPointer(make) ? make : 0;
}
// The name of the point of the vehicle that a seat is at, 0 when it has none. The game also counts places outside as seats, where
// people hold on. Those are not at a seat's point.
static uint32_t seatPoint(Handle car, int seat) {
    const uint64_t own = makeOf(car);
    if (!own) return 0;
    const uint64_t changed = at<uint64_t>(own + 0x670), seating = changed ? changed : at<uint64_t>(own + 0x668);
    const uint64_t all = isPointer(seating) ? at<uint64_t>(seating) : 0;
    const int which = seat + 1;
    if (!isPointer(all) || which < 0 || which >= least<int>(at<uint8_t>(seating + 0x83d), 16)) return 0;
    if (at<int16_t>(seating + 0x7e8 + 2ull * static_cast<uint64_t>(which)) < 0) return 0; // this vehicle does not have the point
    const int row = at<int8_t>(seating + 0x82c + static_cast<uint64_t>(which));
    const uint64_t list = at<uint64_t>(all + 0x30);
    if (row < 0 || row >= at<int>(all + 0x2c) || !isPointer(list)) return 0;
    const uint64_t one = at<uint64_t>(list + 0x30ull * static_cast<uint64_t>(row) + 8), what = isPointer(one) ? at<uint64_t>(one + 0x10) : 0;
    return isPointer(what) ? at<uint32_t>(what + 0xc) : 0;
}
// The main variation, those on top, and the complete look if it has one.
void cars::tellVariations(Handle car) {
    const uint64_t own = makeOf(car);
    if (!own) return;
    char room[116];
    Text line(room);
    line.hex(thingOf(car).model()) << ':';
    for (uint64_t k = 0; k < 9; k++)
        if (const uint32_t one = at<uint32_t>(own + 0xf8 + 8 * k)) line << ' ', line.hex(one);
    line << ", look ", line.hex(at<uint32_t>(own + 0x140));
    report("variations: ", line.c_str());
}
cars::Seat cars::seatKind(Handle car, int seat) {
    constexpr uint32_t wheel = joaat("seat_dside_f");
    if (seatPoint(car, -1) != wheel) return Seat::Unknown; // a vehicle with other names, or a version where we cannot look
    const uint32_t point = seatPoint(car, seat);
    return point == joaat("seat_pside_f") || point == joaat("seat_dside_r") || point == joaat("seat_pside_r") || point == joaat("seat_dside_r2") || point == joaat("seat_pside_r2") ? Seat::Inside : Seat::Outside;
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
