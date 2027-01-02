// What the menu can do to the game. A power is on or off, gets a turn in each frame, and can undo what it did.
#pragma once
#include "things.h"

namespace chancla {

// What every power wants to know, asked once for each frame.
struct Now {
    Handle player = {}, car = {}; // car: nothing when on foot
    Thing body = Thing(), carThing = Thing();
    Vec place = {};    // of the player
    Vec velocity = {}; // of the car, or of the player
    float heading = 0; // of the car, or of the player
    float seconds = 0; // since the last frame, on a real clock
    float gameSeconds = 0; // the same as the game counts, less in slow motion
    uint64_t ms = 0;
    bool isDriving = false, isDead = false, inMission = false, inScene = false;

    Handle mover() const { return car ? car : player; }
    Thing moverThing() const { return car ? carThing : body; }
};

struct Power {
    const char* name;
    bool (*isOn)();
    void (*frame)(const Now& now);
    bool (*stop)(); // switches it off and undoes everything. false: not done yet, ask again in the next frame
};

namespace powers {
void frame();
bool stopAll(); // one turn of it. false: not all are done, ask again
void switchOff(); // all of them, and asks again by itself until each one is done
bool hasBody(); // the player is there, and nothing loads
const Now& now();
int count();
const Power& at(int n);
bool isPlaying(); // the player is there and nothing loads
bool isStory(const Now& now); // offline.cpp
}

// The powers, each in its own file.
extern const Power shieldPower, pardonPower, bodyPower, movesPower, spawnPower, garagePower, driverPower, lookPower, armsPower, castPower, crewPower, travelPower, worldPower,
    streetPower, cameraPower, funPower, rampPower, momentsPower, rewindPower, tailPower, timeStopPower, echoPower, dominoPower, partingPower, stonePower,
    leadPower, launchPower, picturePower, moneyPower, loopPower, grabPower, stormPower, bowlPower, flyPower, meteorPower, editorPower, fleetPower, heroPower, actsPower, controlsPower, convoyPower, ufoPower, chaosPower, wavesPower, marksPower, passagePower, gamesPower, shopPower, watcherPower, gunsmithPower, limitsPower,
    sizesPower, portalsPower, disastersPower, mayhemPower, heroSetsPower, taxiPower, profilePower, dronePower, getawayPower, fitnessPower, sensePower, mapPower, rapidPower,
    gadgetsPower, carGunsPower, revengePower, wearPower;

}
