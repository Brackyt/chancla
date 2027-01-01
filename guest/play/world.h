// Time, weather, water, speed, the street, the cameras, and small wonders.
#pragma once
#include "powers.h"

namespace chancla { class Sheet; }

namespace chancla::world {

// ---- weather.cpp
extern int hour, minute, stopClock, timeSpeed, weather, windSpeed, wet, water, blackout, gameSpeed;
extern const char* const weatherNames[17];
extern const char* const timeSpeedNames[5];
void timeChanged(), weatherChanged(), windChanged(), wetChanged(), waterChanged(), speedChanged();
void lightning();
void readClock(int& h, int& m);
void watchClock(const Now& now); // the rows show the time that it is
uint32_t weatherKey();
void setWeather(uint32_t key); // 0: the game decides
void setClock(int h, int m);
void slow(float speed, uint32_t ms); // for a short moment, by a toy
// ---- sense.cpp
extern int seesPeople;
void uncoverMap(), paintPeople(Sheet& sheet);
extern int framesAhead; // for how many pictures the frames around people run ahead of the camera
extern const char* const framesAheadNames[3];
// ---- street.cpp
extern int people, traffic, calm, panic, noPolice;
void clearStreet(), callCrowd(), tellStreet(int, Text& out);
// ---- camera.cpp
extern int camera, distance, viewAngle, firstPerson, shake, effect, effectStrength, saturation, contrast, exposure, bloom, warmth, grain;
extern const char* const cameraNames[8];
extern const char* const effectNames[15];
void lookChanged(), effectChanged(), firstPersonChanged();
// A camera for a toy that wants to show something. Goes back by itself.
void watch(Handle what, const Vec& from, uint32_t ms, float above = 0); // above: where it looks, seen from the middle
// The same for a toy that leads the camera itself, in each frame. Without it for a moment, the game's own comes back.
// filmEnd: at once, and free flight ends too.
void film(const Vec& from, const Vec& to, float angle), filmEnd();
bool isWatching();
// ---- fun.cpp
extern int fireworks, moneyRain, party, launchPad, carRain;
void strike(), launchAll();

// ---- chaos.cpp
extern int zombies, riot, hole, floating, animalRain;
extern const char* const holeNames[3];
void burnAll(), blowAll(), sweepAll(), stopFires();
// ---- disasters.cpp
extern int quake, hurricane, purge;
extern const char* const quakeNames[4];
// ---- mayhem.cpp: chaos mode
extern int mayhem, mayhemPace;
extern const char* const mayhemPaces[3];
// ---- waves.cpp: enemies that come for the player
extern int squadKind, squadSize;
extern const char* const squadNames[4];
void callSquad(), endSquad(), survival();
void tellSurvival(int, Text& out);
// ---- marks.cpp: on the game's own map
extern int markPolice, markMine;
int markPlace(const Vec& where), markOf(Handle who, uint32_t style);
void unmark(int mark);
bool waypointAt(Vec& where); // the one on the map, by the player or by us. Without its height
// ---- passage.cpp: doors and gates that are no obstacle
extern int openDoors;
void openDoorsChanged(), openDoor(), openVault();
extern int noLimits; // limits.cpp
void toCamera(); // camera.cpp
void jolt(float strength); // a blow that the camera feels, for a moment

}
