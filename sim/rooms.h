// See rooms.cpp.
#pragma once
#include "image.h"
#include "link.h"
#include "world.h"

namespace sim {
uint8_t* newRoom(size_t size);
void roomIsAt(uint8_t* room, uint64_t there, const chancla::Image& image);
void forgetRooms();
std::vector<chancla::Range> roomRanges(); // all that are in the game, also of builds that left
uint64_t roomBehind(uint64_t place, size_t size); // 0: none
bool enterFrame(uint64_t to, uint64_t lock);
bool enterLaw(uint64_t to, uint64_t lock, uint64_t* answer);
uint64_t entryBehind(uint64_t value);
void makeReal(chancla::Link& link);
uint64_t realLockTake(uint64_t lock);
void realLockDrop(uint64_t lock);
uint64_t original(uint64_t value); // the game's own routine behind an address of it
}
