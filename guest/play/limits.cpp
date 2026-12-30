// Places where the game forbids weapons, stealing cars or running. Each has its limits written on it, and the game has a
// switch for its own scripts that makes all of them count for nothing. Nothing else is touched.
#include "menu.h"
#include "world.h"

namespace chancla {

int world::noLimits;

namespace {

constexpr int limits = 87;
bool isOurs; // the switch is as it is because of us
uint64_t next_, lookAt;

bool isOff() { return game<uint8_t>(Fact::LimitsAreOff) != 0; } // where that is not known: no

// The numbers of the limits that hold where the player stands, into the log.
int tellLimits(const char* when) {
    if (!known(Fact::LimitHere)) return 0;
    char room[80];
    Text text(room);
    int count = 0;
    for (int i = 0; i < limits; i++)
        if (native<bool>(Fact::LimitHere, false, i)) text << (count++ ? " " : "") << i;
    report(when, count ? room : "none");
    return count;
}

void putBack() {
    if (isOurs) native(Fact::LimitsOff, false);
    isOurs = false, next_ = lookAt = 0;
}

void frame(const Now& n) {
    if (!world::noLimits) return putBack();
    if (n.ms < next_) return;
    next_ = n.ms + 500;
    if (!isOurs) {
        if (isOff()) return; // the story did it, and will undo it
        tellLimits("limits here: ");
        isOurs = true, lookAt = n.ms + 2000;
    }
    if (!isOff()) native(Fact::LimitsOff, true); // a script may have put them back
    if (!lookAt || n.ms < lookAt) return;
    lookAt = 0;
    if (tellLimits("limits here, lifted: ")) problem("L1", "No restricted areas", "some limits are still there");
}

}

const Power limitsPower = {"No restricted areas", [] { return world::noLimits != 0; }, frame, [] {
                               world::noLimits = 0, putBack();
                               return true;
                           }};

}
