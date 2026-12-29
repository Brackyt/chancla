// What the player looks at.
#pragma once
#include "powers.h"

namespace chancla {

struct Look { Vec eye, ahead; };
Look lookNow(const Now& n);
// The one right under the middle of the screen, or else the one nearest to it. Nothing: nobody there.
Handle lookedAt(const Now& n, Kind kind, float reach = 80);
// Where the middle of the screen meets the world itself, at most so far away.
Vec lookedPlace(const Now& n, float reach, Handle ignore);

}
