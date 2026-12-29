// Vehicles: bringing them, dressing them, keeping them, and how they drive.
#pragma once
#include "make.h"

namespace chancla::cars {

// ---- bringing (garage.cpp)
void useVehicle(int row);
bool bring(uint64_t model, const SavedCar* dressed, const char* name);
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
void spinCar(int, int by), tellCar(int, Text& out), chooseCar();
void bringHere(), getIn(), repairIt(), blowUp(), removeIt(), removeFleet();
void spinLock(int, int by), tellLock(int, Text& out), spinStrong(int, int by), tellStrong(int, Text& out), spinStill(int, int by), tellStill(int, Text& out), spinDoors(int, int by), tellDoors(int, Text& out);

// ---- dressing (dress.cpp)
void dress(Handle car, const SavedCar& as);
void paint(Handle car, int zones, int colour); // zones: bits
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
extern int safe, clean, fuel, tyres, topSpeed, enginePower, grip, drift, brakes, hop, boost, onWater, glue, pull, rainbow, autopilot;
extern const char* const pullNames[5];
void driveToWaypoint(), driveAround();

}
