// Vehicles: bringing them, dressing them, keeping them, and how they drive.
#pragma once
#include "make.h"

namespace chancla { class Sheet; }

namespace chancla::cars {

// ---- bringing (garage.cpp)
void useVehicle(int row);
bool bring(uint64_t model, const SavedCar* dressed, const char* name, bool isInside = false, const CarLook* look = nullptr); // isInside: whatever the settings say
void removeLast();
void removeCurrent();
void walkToLast(); // puts the player back into the last vehicle
void store(int slot);
void fetch(int slot);
void tellStored(int slot, Text& out);
bool copyCar(Handle car, SavedCar& out);
const char* nameOf(uint64_t model);

// ---- fleet.cpp: every vehicle that was brought and is still there
void addToFleet(Handle car);
bool isMadeStrong(Handle car); // "Nothing hurts it" is on for this one
void spinCar(int, int by), tellCar(int, Text& out), chooseCar();
void bringHere(), getIn(), repairIt(), blowUp(), removeIt(), removeFleet();
void spinLock(int, int by), tellLock(int, Text& out), spinStrong(int, int by), tellStrong(int, Text& out), spinStill(int, int by), tellStill(int, Text& out), spinDoors(int, int by), tellDoors(int, Text& out);

// ---- controls.cpp: what one can press, turn or open
extern int engineOff, lights, indicators, alarm, siren, horn, locked;
extern const char* const lightNames[3];
extern const char* const indicatorNames[4];
void controlChanged(), spinDoor(int which, int by), tellDoor(int which, Text& out), doorsOff(), windows(), popTyres(), nextSeat();
enum class Seat : uint8_t { Unknown, Inside, Outside };
Seat seatKind(Handle car, int seat); // seat: as the game counts, -1 at the wheel

// ---- gadgets.cpp: not to be seen, not to be stopped
extern int hidden, passing;
extern const char* const passNames[4];
// ---- carguns.cpp
extern int guns, gunButton, gunAim;
extern const char* const gunNames[7];
extern const char* const gunButtons[4];
extern const char* const gunAims[3];

// ---- convoy.cpp: vehicles with drivers that come along
extern int convoyKind, convoySize;
extern const char* const convoyNames[5];
void callConvoy(), endConvoy(), callPolice();
bool isEscort(Handle person);

// ---- dressing (dress.cpp)
void dress(Handle car, const SavedCar& as);
void tellVariations(Handle car); // for the log
void paint(Handle car, int zones, int colour); // zones: bits
void notePaint(Handle car), paintAsBefore(Handle car, int zones = 15); // before the first change, and back to that. 8: the finish
void repair();
void repair(Handle car);
void sitIn(Handle car); // garage.cpp
void wash();
void flip();
void allDoors();
void fullyTuned();
void newPlate();
void spinPart(int which, int by);
void tellPart(int which, Text& out);
// The workshop: the same parts, kind after kind, with a camera on them
extern int workCamera;
void spinWork(int, int by), tellWork(int, Text& out), spinWorkPart(int, int by), tellWorkPart(int, Text& out), takeWorkOff(), undoWork();
int partKinds();
const char* partKind(int which);
extern const char* const colourNames[28];
extern const char* const finishNames[8];
extern const char* const neonNames[12];
extern int colour1, colour2, colour3, finish, neon, height, wheelSize, rimSize, camber, width;
void tellPaint(int zone, Text& out); // what the vehicle has, when that is none of ours
void colourChanged(), finishChanged(), neonChanged(), stanceChanged();

// ---- gauge.cpp
extern int speedometer;
void paintSpeed(Sheet& sheet, float seconds);

// ---- driving (driver.cpp)
extern int nitro;
extern int safe, clean, fuel, tyres, topSpeed, enginePower, grip, drift, brakes, hop, boost, onWater, underWater, glue, pull, rainbow, rainbowPace, glow, autopilot;
extern const char* const underNames[3];
extern const char* const paceNames[3];
extern const char* const pullNames[5];
// How somebody drives, in the game's own words: the one its drivers in a real hurry have. They overtake, take the other side
// of the road and run red lights, but still brake for what they cannot get around.
inline constexpr int drivesFast = 0x510217;
void skilled(Handle driver); // the best driver there is, and no racing driver: those take corners too fast
extern const char* const autopilotNames[3];
void driveToWaypoint(), driveAround(), autopilotChanged(), stopAutopilot();
bool isAutopilot(); // it drives right now
struct Manner {
    int mode;         // of the order that the vehicle gets. 0: the driver is told, not the vehicle
    float speed;      // m/s, at most
    int style;
    float push, race; // of the driver, 0 to 1
    float brakes, bends; // how hard the driver thinks the vehicle can brake, and how fast it can take a bend. 1: as it is
    int brake;        // ours, for what is in front: brakeNames
    bool backsUp;     // when it is stuck
};
constexpr int alongTheRoute = 0x4000000, otherSide = 0x200; // of the road, against the traffic
constexpr int getaway = 4, getawayStyle = 0x199003; // the order that the other one of the two flees with. It has no destination of its own
// What a vehicle was told: the order itself, and what that is made of further down.
struct Orders {
    enum Kind : uint32_t { flee = 0x1d2, bend = 0x203 }; // getting away, and the way through the next few meters
    static constexpr uint32_t style = 0x140, speed = 0x1d4;
    struct One { uint64_t place; uint32_t kind; } one[6];
    int count = 0;
    explicit Orders(Thing car);
};
void tellTrip(int which, Text& out); // 0: this one or the last, 1: the one before

// ---- the player's own way of driving (tuner.cpp)
namespace tune {
enum : int { who, fastest, push, race, brake, brakes, bends, backsUp, firstHabit, habits = 11, count = firstHabit + habits };
}
extern const char* const whoNames[2];
extern const char* const brakeNames[4];
Manner tuned(), recklessly();
void setUpTuning(), tuningChanged(), startTuning(int which), useTuning(int slot), keepTuning(int slot), tellTuning(int slot, Text& out);
bool hasHabits(); // the getaway has its own

}
