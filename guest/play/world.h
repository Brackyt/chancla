// Time, weather, water, speed, the street, the cameras, and small wonders.
#pragma once
#include "powers.h"

namespace chancla::world {

// ---- weather.cpp
extern int hour, minute, stopClock, timeSpeed, weather, windSpeed, wet, water, blackout, gameSpeed;
extern const char* const weatherNames[17];
extern const char* const timeSpeedNames[5];
void timeChanged(), weatherChanged(), windChanged(), wetChanged(), waterChanged(), speedChanged();
void lightning();
void readClock(int& h, int& m);
uint32_t weatherKey();
void setClock(int h, int m);
void slow(float speed, uint32_t ms); // for a short moment, by a toy
// ---- street.cpp
extern int people, traffic, calm, panic, noPolice;
void clearStreet(), callCrowd();
// ---- camera.cpp
extern int camera, distance, viewAngle, firstPerson, shake, effect, effectStrength, saturation, contrast, exposure, bloom, warmth, grain;
extern const char* const cameraNames[8];
extern const char* const effectNames[15];
void lookChanged(), effectChanged(), firstPersonChanged();
// A camera for a toy that wants to show something. Goes back by itself.
void watch(Handle what, const Vec& from, uint32_t ms);
bool isWatching();
// ---- fun.cpp
extern int fireworks, moneyRain, party, launchPad, carRain;
void strike(), launchAll();

}
