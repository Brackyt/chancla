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
void cancelComing(); // people who were ordered and are not there yet
void becomeLooked();
void biteLooked(); // the body that is ours right now attacks
bool wholeOutfit(uint64_t& model, uint32_t& outfit); // the one that is worn, if it came from the menu
void wearWhole(uint64_t model, uint32_t outfit);
const char* nameOfWhole(uint64_t model, uint32_t outfit);
// Puts the next clothes that fit on somebody, from this row of the list (-1: anywhere). false: still busy with the last one
bool dressSomebody(Handle who, uint64_t model, int by, int from);

// ---- shop.cpp: single clothes, hair, beard, make-up, tattoos
extern int shopCamera, keepsClothes;
extern const char* const shopCameras[3];
void spinKind(int, int by), tellKind(int, Text& out), spinGarment(int, int by), tellGarment(int, Text& out), spinColour(int, int by), tellColour(int, Text& out);
void takeOffKind(), takeOffSpot(int spot), tellSpot(int spot, Text& out), asBefore();
void forgetPieces(); // a whole outfit was put on, so single pieces are not put back any more
void takeOverLooks();
bool wearVest(); // with plates. false: it cannot be put on now, and the player was told why
void useDress(int slot), keepDress(int slot), tellDress(int slot, Text& out);
// ---- wear.cpp: any thing of the game, on the body
extern int wearSpot;
extern const char* const spotNames[7];
void wearObject(int row), wearReady(int which), tellReady(int which, Text& out), wearLooked(), wearSpotChanged();
void spinWorn(int, int by), tellWorn(int, Text& out), moveWorn(int way, int by), tellWornMove(int way, Text& out); // way: Way3
void takeWornOff(), takeAllOff();
// ---- acts.cpp: animations
void act(int row), stopAct();
void playClip(Handle who, uint32_t dictionary, uint32_t clip = joaat("base"), int ms = -1); // has to be loaded. ms: only once, for that long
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
void enlist(Handle person, uint32_t weapon, bool withConvoy = false); // one more bodyguard
bool endEnlisted(); // those who came with the convoy. true: there were some
// ---- sides.cpp
enum Camp : int { prey, dead, riotA, riotB, riotC, foe };
uint32_t sideOf(Camp camp);
void hate(uint32_t who, uint32_t whom);
void makeFearless(Handle person);
// One against another. The game's own order to fight comes first. Who does not really shoot or hit then gets help.
struct Duel {
    uint64_t since, toldAt, shotAt, actAt; // shotAt: or hit
    int tries; // that the game had to do it from close by
    bool walks, isHelped; // walks: sent closer by us
};
void engage(const Now& n, Duel& d, Handle who, Handle target);
void watch(const Now& n, Duel& d, Handle who); // in each frame: a shot is over quickly
void fightOn(const Now& n, Duel& d, Handle who, Handle target, uint32_t gun, int harm); // a few times a second. gun 0: with the fists
void callGuards();
extern int fights, fightsPolice, guardCount, guardLook, guardGun, guardSafe, guardForm;
extern const char* const fightNames[3];
extern const char* const guardLooks[8];
extern const char* const guardGuns[7];
extern const char* const formNames[4];
extern const Catalog armoury, theirMoves, wearables;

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
