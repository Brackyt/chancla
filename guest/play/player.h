// The player's own body, and what it holds.
#pragma once
#include "powers.h"

namespace chancla::player {

// ---- body.cpp
extern int godMode, endlessFocus, onBike, stamina, lungs, standing, unseen, ignoredByAll, drunk, clean;
void heal(), armour(), wash();
void guardFocus(const Now& now, const char* during); // right after loading
// ---- law.cpp
extern int neverWanted, stars, holdStars;
void starsChanged(), watchStars(const Now& now);
// ---- sixth.cpp: police at six stars
bool openSixth(); // whether police come then
void closeSixth(), holdSixth(const Now& n);
// ---- profile.cpp: the criminal profile
extern int keepProfile;
void spinProfile(int, int by), tellProfile(int, Text& out);
// ---- fitness.cpp: how fit Jason and Lucia are
extern int fitWho, staysFit, staysFed;
extern const char* const fitNames[3];
void spinSkill(int skill, int by), tellSkill(int skill, Text& out), spinWeight(int, int by), tellWeight(int, Text& out), spinMost(int which, int by), tellMost(int which, Text& out);
void trainAll(), showBody();
// ---- money.cpp
void cash();
bool pay(int dollars); // as far as the wallet has room
// ---- moves.cpp
extern int jump, run, noFallDamage, airJumps, slam, swim;
void leap(); // one jump from where they stand, for a body that has none of its own
// ---- hero.cpp: what no human can do
extern int noClip, clipSpeed, flight, flightSpeed, flightPose, jetpack, glide, wallRun, punch, heat;
extern const char* const poseNames[2];
void shout();
bool isFlying(); // until both feet are on the ground again
// ---- revenge.cpp: whoever attacks gets it back
extern int revenge, revengeWhen;
extern const char* const revengeNames[6];
extern const char* const revengeWhens[3];
// ---- heroes.cpp: many of all these at once
void beHero(int which), tellHero(int which, Text& out);
// ---- gunsmith.cpp: the parts of the gun in your hands
extern int gunCamera;
void spinGunKind(int, int by), tellGunKind(int, Text& out), spinGunPart(int, int by), tellGunPart(int, Text& out), takeGunPartOff(), undoGun();
// ---- arms.cpp
void useWeapon(int row);
extern int endlessAmmo, noReload, rounds, noRecoil, noSpread, rapid, force;
extern const char* const rapidNames[4];
extern const char* const roundNames[8];
extern int homing, trigger, special;
extern const char* const homingNames[3];
extern const char* const triggerNames[3];
extern const char* const specialNames[6];
void useGuns(int slot), keepGuns(int slot), tellGuns(int slot, Text& out);
void allWeapons();
void giveTo(Thing body, uint32_t weapon); // the game needs some frames for it
uint32_t weaponInHand(); // 0: none
void equip(Handle who, uint32_t weapon);
void armSoon(Handle who, uint32_t weapon); // one after another, without a word when it does not work

}
