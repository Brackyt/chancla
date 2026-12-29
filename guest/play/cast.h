// Being somebody else, clothes, friends at one's side, and things put down in the world.
#pragma once
#include "make.h"

namespace chancla::cast {

// ---- cast.cpp
void usePerson(int row);
void useObject(int row);
void backToMyself();
void spinOutfit(int, int by);
void tellOutfit(int, Text& out);
void removeObjects(), removeLastObject();
extern int asFriend, objectsStay;
extern const char* const asNames[3];
// ---- crew.cpp
void welcome(Handle person, uint64_t model); // a friend from now on
void sendAway();
extern int dance;

}
