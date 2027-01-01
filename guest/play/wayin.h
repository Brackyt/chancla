// Getting into the player's vehicle. The game is told only the seat and chooses a door by itself, also one where somebody sits
// already, and then pulls them out. So everybody first walks to the door of their own seat.
#pragma once
#include "powers.h"

namespace chancla {

class WayIn {
public:
    // The nearest free seat with a place at a door, or behind one. `taken`: bits of the seats that others are on the way to. -1: none
    static int seatFor(const Now& n, const Vec& from, uint32_t taken, bool alsoUnknown = false);

    void begin(const Now& n, Handle who, int seat, float pace);
    void frame(const Now& n, Handle who); // in each one while it is on
    void stop() { since_ = 0; }
    bool isOn() const { return since_ != 0; }
    uint32_t bit() const { return since_ ? 1u << seat_ : 0; }
    uint64_t since() const { return since_; }
    bool wasPut() const { return step_ == Step::Put; }

private:
    enum class Step : uint8_t { Walks, GetsIn, Put };
    void put(const Now& n, Handle who);

    Handle car_;
    Vec goal_;
    uint64_t since_ = 0, next_ = 0; // since: 0, not on the way
    float pace_ = 2;
    int seat_ = 0;
    Step step_ = Step::Walks;
    bool hasDoor_ = false;
};

}
