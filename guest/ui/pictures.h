// The game's own pictures of vehicles and weapons. They are drawn by the game, over everything of ours.
#pragma once
#include "base.h"

namespace chancla::pictures {

// In each frame in which it is to be seen, from the script side. x, y: the middle. `isShown` false: only load it.
void show(uint64_t name, float x, float y, float w, float h, float alpha, bool isShown = true);
bool isReady(uint64_t name);
// From the render side: the game empties its list before some frames, this puts ours back.
void refill();

}
