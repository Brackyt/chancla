// The player's own body, and what it holds.
#pragma once
#include "powers.h"

namespace chancla::player {

// ---- body.cpp
extern int godMode, stamina, lungs, standing, unseen, ignoredByAll, drunk, clean;
void heal(), armour(), wash();
// ---- law.cpp
extern int neverWanted, stars, holdStars;
void starsChanged(), watchStars(const Now& now);
// ---- money.cpp
void cash();
// ---- moves.cpp
extern int jump, run, noFallDamage, airJumps, slam, swim;
// ---- arms.cpp
void useWeapon(int row);
extern int endlessAmmo, noReload, rounds, noRecoil, force;
extern const char* const roundNames[8];
void allWeapons();

}
