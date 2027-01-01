// The inventions. Each one is fun within ten seconds, and all of them work while the menu is open.
#pragma once
#include "make.h"

namespace chancla::toys {

// ---- ramp.cpp: a solid ramp in front of any vehicle. The traffic drives up on it, and the game's own physics does the rest
extern int ramp, rampAngle, rampForce, rampSlow, rampCamera, rampWay, rampTurned, rampSide;
extern const char* const rampAngles[3];
extern const char* const rampSlows[3];
extern const char* const rampWays[2];
extern const char* const rampSides[3];
void rampChanged(), tellRamp(int which, Text& out), clearRecords();
// ---- moments.cpp: keep this very moment, and come back to it
void keepMoment(int slot), relive(int slot), tellMoment(int slot, Text& out);
// ---- rewind.cpp: the last 20 seconds, backwards
extern int rewindReady, rewindSpeed;
void rewindNow(), rewindByTap(), rewindChanged();
void tellRewind(int, Text& out);
// ---- tail.cpp: every vehicle that is touched hangs on
extern int tail;
// ---- timestop.cpp: the world stands still, blows add up, then all at once
extern int timeStop;
// ---- echo.cpp: do something, then do something else beside yourself
void echo(), echoTogether(), echoClear();
void tellEcho(int, Text& out);
// ---- domino.cpp
void buildDominoes(), tipDominoes(), clearDominoes();
extern int dominoes;
// ---- launch.cpp: a huge ramp in front of the player
extern int hugeSize, hugeSpeed;
extern const char* const hugeSizes[3];
void hugeRamp(), hugeAway();
// ---- loop.cpp: a looping in front of the player
extern int loopSize, loopSpeed, loopLeads, loopFilm;
extern const char* const loopSizes[3];
void looping(), loopAway();
// ---- grab.cpp: lifts what the player looks at, and throws it
extern int grab, grabFar, grabThrow;
// ---- storm.cpp: a tornado
extern int tornado, tornadoGoes, tornadoForce, tornadoMe, tornadoSky;
extern const char* const tornadoWays[3];
// ---- bowl.cpp: ten cars are the pins
void bowl(), bowlAway();
// ---- fly.cpp
extern int flying, flySpeed, flyInverted;
// ---- ufo.cpp
extern int ufo, ufoBeam;
// ---- drone.cpp
extern int drone, droneView, droneDrops, droneCrash, droneSpeed, droneRange;
extern const char* const droneViews[2];
extern const char* const droneLoads[4];
// ---- meteor.cpp: burning cars from the sky
extern int meteors, meteorOften, meteorAim;
extern const char* const meteorOftens[3];
extern const char* const meteorAims[2];
// ---- portals.cpp: in at one, out at the other
extern int portalGun, portalSize;
extern const char* const portalSizes[2];
void portalHere(int which), portalShot(), portalsAway(); // portalShot: one after the other, where the gun hits
// ---- sizes.cpp: giants and dwarfs, in percent
inline constexpr int usualSize = 100;
extern int sizeMe, sizeCar, sizePeople, sizeCars, sizeFeet;
// ---- parting.cpp: the traffic ahead slides out of the way
extern int parting;
// ---- stone.cpp: a vehicle that skips over water like a flat stone
extern int stone;
// ---- lead.cpp: whoever walks by joins the parade
extern int parade;

// ---- games.cpp: against the clock, and against oneself
extern int driftPoints, stuntPoints, speedTop, raceLength;
void race(), tellRace(int, Text& out);
// ---- taxi.cpp: people who want a ride
void taxi(), anotherCustomer(), bringTaxi(), tellTaxi(int, Text& out);
bool isTaxi(); // on duty
// ---- getaway.cpp: robbers who need a driver
extern int getawayHeat;
extern const char* const getawayHeats[5];
void getaway(), anotherGetaway(), bringGetawayCar(), tellGetaway(int, Text& out);
bool isGetaway();

// What two taps on D-pad Left do without the menu.
extern const char* const quickNames[8];
void quick();

enum Record { bestFlight, bestHeight, bestAir, bestSkips, bestSkipWay, bestTail, bestBlast, bestDominoes, bestJump, bestBowling, bestDrift, bestStunt, bestSpeed, bestWave, bestRace, bestTaxi, bestDrone, bestHaul };
bool isRecord(Record which, float value); // and keeps it
float recordOf(Record which);

}
