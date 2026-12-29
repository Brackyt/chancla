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
void rewindNow();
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
// ---- parting.cpp: the traffic ahead slides out of the way
extern int parting;
// ---- stone.cpp: a vehicle that skips over water like a flat stone
extern int stone;
// ---- lead.cpp: whoever walks by joins the parade
extern int parade;

// What two taps on D-pad Left do without the menu.
extern const char* const quickNames[8];
void quick();

enum Record { bestFlight, bestHeight, bestAir, bestSkips, bestSkipWay, bestTail, bestBlast, bestDominoes };
bool isRecord(Record which, float value); // and keeps it
float recordOf(Record which);

}
