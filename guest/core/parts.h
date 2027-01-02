// What the parts of our code in the game know about each other.
#pragma once
#include "base.h"

namespace chancla {

class Sheet;

// Our code runs in another script of the game each time. What the game notes down for one script, only that script can take back:
// while one of these exists, it is always the same one.
class SameScript {
public:
    explicit SameScript(bool isNeeded = true);
    ~SameScript();
    SameScript(const SameScript&) = delete;
    bool isGood() const { return slot_ != 0; }

private:
    uint64_t slot_ = 0, before_ = 0;
    alignas(16) uint64_t stand_[0xa0 / 8] = {};
};

// True when no script ran for a while: the pause menu, or a loading screen. Then nothing is shown and no button taken.
bool isPaused();

namespace button {
inline constexpr uint32_t l3 = 0x2, r3 = 0x4, options = 0x8, up = 0x10, right = 0x20, down = 0x40, left = 0x80, l2 = 0x100, r2 = 0x200,
                          l1 = 0x400, r1 = 0x800, triangle = 0x1000, circle = 0x2000, cross = 0x4000, square = 0x8000, touchpad = 0x100000,
                          arrows = up | right | down | left;
}

struct Sticks {
    float leftX = 0, leftY = 0, rightX = 0, rightY = 0, l2 = 0, r2 = 0; // -1 to 1, up is -1
};

namespace pad {
uint32_t held();
// What was pressed since the last time somebody asked.
uint32_t takePressed();
Sticks sticks();
// How far a finger slid on the touch pad to the right and down since the last time, in widths of the pad.
void takeSlide(float& x, float& y);
// Those that the game does not get to see right now.
uint32_t kept();
// The game does not see these from now on.
void keepFromGame(uint32_t buttons);
// Nor these, as long as a toy says so. Each toy has a number of its own, up to 3.
void keepForToy(uint32_t buttons, int toy = 0);
// Nor these, until each of them has been let go.
void keepUntilReleased(uint32_t buttons);
// The game believes that these are held, as long as this says so.
void pushForGame(uint32_t buttons);
// And that these are not, for a moment and with a finger on them: the next moment is a new press.
void liftForGame(uint32_t buttons);
// The game believes that the right stick is there. The player's own hand is stronger.
void steerForGame(bool on, float x, float y);
// The game does not see the right stick, so the camera stands still.
void keepRightStick(bool on);
// The game does not see the sticks and triggers either, as for a camera that flies.
void keepSticks(bool on);
}

namespace menu {
void frame(Sheet& sheet);
void wait(); // nothing is shown and no button counts: there is no player right now
bool isOpen();
}

// The console's keyboard.
namespace keyboard {
bool isOpen();
bool open(const char* title); // false when the console does not want to right now
bool take(char* text, int size); // true once, when something was typed in
void frame();
}

}
