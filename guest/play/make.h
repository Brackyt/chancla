// Puts vehicles, people and things into the world: one after another, each step in a frame of its own.
#pragma once
#include "powers.h"

namespace chancla {

// A vehicle as the game itself makes those of a company: by variations of its model. They bring the body, the paint and what is on
// it. `own` is what makes it that company's. Where that is no whole vehicle, it goes onto the first whole one of the others.
struct CarLook {
    uint32_t own, clean, used, plain;
};

struct Order {
    Kind kind;
    uint64_t model;
    Vec place;              // of the ground under it; for an object of its own middle
    float heading;
    float pitch = 0;        // objects only
    int tag = 0;
    void (*done)(Handle made, int tag) = nullptr; // with nothing when it did not work
    const CarLook* look = nullptr; // vehicles only
};

namespace maker {
bool add(const Order& order); // false: too many are waiting
int waiting();
void cancel(void (*done)(Handle, int)); // all orders of one feature. `done` is not called for them any more
const char* lastProblem();
int madePeople(); // still alive
}

// Something that a feature made and has to take away again.
template <int most> class Made {
public:
    void add(Handle h) {
        if (h && count < most) list[count++] = h;
    }
    void drop(int i) { // the place is taken by the last one
        remove(list[i]);
        list[i] = list[--count];
    }
    // A few in each frame. True when all are gone.
    bool clear(int atOnce = 4) {
        while (count > 0 && atOnce-- > 0) drop(count - 1);
        return count == 0;
    }
    void forgetLost() {
        for (int i = 0; i < count; i++)
            if (!exists(list[i])) list[i--] = list[--count];
    }
    Handle list[most];
    int count = 0;
};

}
