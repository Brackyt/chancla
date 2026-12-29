// Being somebody else, clothes, the people we brought, and things put down in the world.
#pragma once
#include "make.h"

namespace chancla {
struct Catalog;
}

namespace chancla::cast {

// ---- cast.cpp
void usePerson(int row);
void backToMyself();
void spinOutfit(int, int by);
void tellOutfit(int, Text& out);
extern int asFriend;
extern const char* const asNames[4];
void becomeLooked();
void biteLooked(); // the body that is ours right now attacks
void useLook(int slot), keepLook(int slot), tellLook(int slot, Text& out);
// Puts the next clothes that fit on somebody, from this row of the list (-1: anywhere). false: still busy with the last one
bool dressSomebody(Handle who, uint64_t model, int by, int from);

// ---- acts.cpp: animations
void act(int row), stopAct();
void playClip(Handle who, uint32_t dictionary); // has to be loaded
bool clipReady(uint32_t dictionary); // asks for it
// ---- crew.cpp: the people we brought, one by one or all of them
enum Job : int { follows, guards, stays, walks, jobCount };
void welcome(Handle person, int job); // one of ours from now on
void clothesFound(Handle person, int row);
void sendAway();
void cloneMe();
void spinWho(int, int by), tellWho(int, Text& out), chooseLooked();
void spinJob(int, int by), tellJob(int, Text& out);
void spinSafe(int, int by), tellSafe(int, Text& out);
void spinAct(int, int by), tellAct(int, Text& out);
void spinClothes(int, int by), tellClothes(int, Text& out);
void arm(int row), armLikeMe(), armAll(int row), disarm();
void comeHere(), getUp(), attackLooked(), standDown(), intoCar(), outOfCar(), copyThem(), letGo(), takeAway();
void actThem(int row);
bool isOurs(Handle person), isPolice(Thing person);
void enlist(Handle person, uint32_t weapon); // one more bodyguard
void callGuards();
extern int fights, fightsPolice, guardCount, guardLook, guardGun, guardSafe, guardForm;
extern const char* const fightNames[3];
extern const char* const guardLooks[8];
extern const char* const guardGuns[7];
extern const char* const formNames[4];
extern const Catalog armoury, theirMoves;

// ---- editor.cpp: the things we put down
void useObject(int row);
void removeObjects(), removeLastObject();
void spinThing(int, int by), tellThing(int, Text& out), chooseThing(), copyLooked();
enum Way3 : int { leftRight, nearFar, downUp, turnBy, tiltBy, leanBy };
void moveThing(int way, int by), tellMove(int way, Text& out);
void onGround(), upright(), copyThing(), removeThing();
void spinHeld(int, int by), tellHeld(int, Text& out), spinSolid(int, int by), tellSolid(int, Text& out);
void useBuild(int slot), keepBuild(int slot), tellBuild(int slot, Text& out);
extern int objectsStay, carry, moveStep, turnStep, buildHere;
extern const char* const moveSteps[5];
extern const char* const turnSteps[5];
extern const char* const buildPlaces[2];

}
