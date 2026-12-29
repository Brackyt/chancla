// Takes the player, or the vehicle, to another place without a fall.
#pragma once
#include "powers.h"

namespace chancla::travel {

enum class How { OnGround, FindGround, Exact, Inside };
constexpr float sameHeading = 1000;

bool go(const char* name, const Vec& to, float heading, How how, void (*arrived)() = nullptr);
bool isBusy();
void toWaypoint();
void back(); // to where the last trip began
void up();   // a bit up and ahead, for when one is stuck
void usePlace(int row);
extern int withCar;

}
