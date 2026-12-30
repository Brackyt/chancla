// Vehicles: bringing them, dressing them, keeping them, and how they drive.
#pragma once
#include "make.h"

namespace chancla::cars {

// ---- bringing (garage.cpp)
void useVehicle(int row);
bool bring(uint64_t model, const SavedCar* dressed, const char* name, bool isInside = false); // isInside: whatever the settings say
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

// ---- convoy.cpp: vehicles with drivers that come along
extern int convoyKind, convoySize;
extern const char* const convoyNames[5];
void callConvoy(), endConvoy(), callPolice();
bool isEscort(Handle person);

// ---- dressing (dress.cpp)
void dress(Handle car, const SavedCar& as);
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
int partKinds();
const char* partKind(int which);
extern const char* const colourNames[28];
extern const char* const finishNames[8];
extern const char* const neonNames[12];
extern int colour1, colour2, colour3, finish, neon, height, wheelSize, rimSize, camber, width;
void colourChanged(), finishChanged(), neonChanged(), stanceChanged();

// ---- driving (driver.cpp)
extern int safe, clean, fuel, tyres, topSpeed, enginePower, grip, drift, brakes, hop, boost, onWater, underWater, glue, pull, rainbow, rainbowPace, glow, autopilot;
extern const char* const underNames[3];
extern const char* const paceNames[3];
extern const char* const pullNames[5];
// How somebody drives, in the game's own words. The game's own hurried drivers have 0x110214: they do not stop for vehicles,
// people or red lights, do not care how fast a road is meant to be, and take the other side of the road. On top of that
// around what stands, people and things (0x28), and beside the road where it has to be (0x100).
inline constexpr int drivesCalmly = 0x104087, drivesFast = 0x11023c, drivesWildly = 0x11033c;
void hurry(Handle driver, bool on); // skill, nerve and pace of a racing driver
extern const char* const autopilotNames[3];
void driveToWaypoint(), driveAround(), autopilotChanged(), stopAutopilot();

}
