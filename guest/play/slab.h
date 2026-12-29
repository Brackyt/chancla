// Big things to drive on, put together from many of the same small ramp.
#pragma once
#include "make.h"

namespace chancla {

// The surface of the small one, in its own axes: from the low end up to the high one.
struct Slab {
    float low, height, length, slope, middle, width; // low: along itself; height: of the surface there
    bool isTurned;                                   // it goes up backwards
};
const Slab& slab(); // a guess until the first one was looked at

// Where the surface of one of them has to be.
struct Plate {
    Vec low;    // the middle of its lower end
    Vec along;  // which way it goes up
    Vec normal; // away from it, to the side that is driven on
};

class Track {
public:
    static constexpr int most = 54;
    // layOut: before all of them are put in place, as their size may be known better by then.
    constexpr Track(const char* name, void (*layOut)(), Plate (*plateOf)(int), void (*came)(Handle, int)) : name_(name), layOut_(layOut), plateOf_(plateOf), came_(came) {}
    bool isOn() const { return count_ > 0 || isClearing_; }
    bool isReady() const { return count_ > 0 && !isClearing_ && here_ >= count_; }
    bool canBuild() const; // says so when it cannot right now
    void build(int count); // those that are there already only move
    void add(Handle h, int i);
    void frame(const Now& n);
    void away() { isClearing_ = isClearing_ || count_ > 0; }
    bool clear(); // true when all are gone
    void passes(Handle car, bool on) const; // whether this vehicle goes through them

private:
    void put(int i) const;
    void putAll() const;
    void measure(const Now& n);

    const char* name_;
    void (*layOut_)();
    Plate (*plateOf_)(int);
    void (*came_)(Handle, int);
    Handle piece_[most] = {};
    int count_ = 0, ordered_ = 0, here_ = 0, looks_ = 0;
    bool isClearing_ = false;
    uint64_t lookAt_ = 0;
};

}
