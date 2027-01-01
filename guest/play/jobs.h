// What the jobs at the wheel have in common: people who get in, and a place on the map to bring them to.
#pragma once
#include "powers.h"

namespace chancla::jobs {

bool roadAt(const Vec& near, Vec& road);
void calm(Handle who); // kept by us from now on, and does only what we say
void letGo(Handle& who); // gets out, walks away, and the game may take them away again
void takeOut(Handle& who, const Now& n); // the same with somebody who is dead, or the seat stays taken
void showMeters(const char* name, float far);
void light(const Vec& where, int r, int g, int b); // a column that is seen from far away

// The waypoint on the map. What the player had there before comes back in the end, and one that they set meanwhile stays.
class Lead {
public:
    void begin();
    void to(const Vec& where);
    void off();
    void end();
    const Vec& goal() const { return goal_; }

private:
    Vec goal_, own_;
    bool leads_ = false, hadOwn_ = false;
};

}
