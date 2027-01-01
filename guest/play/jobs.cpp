#include "jobs.h"
#include "menu.h"
#include "world.h"

namespace chancla {

bool jobs::roadAt(const Vec& near, Vec& road) {
    alignas(16) static Vec place;
    alignas(16) static float heading[4];
    place = {}, heading[0] = 0;
    const bool isRoad = native<bool>(Fact::RoadNear, near, &place, &heading[0], 1, 3.0f, false) && place.isSane() && (place.x != 0 || place.y != 0);
    road = place;
    return isRoad;
}

void jobs::calm(Handle who) {
    keep(who);
    native(Fact::CalmPerson, who, true), native(Fact::KeepTask, who, true);
}

void jobs::letGo(Handle& who) {
    if (exists(who)) {
        native(Fact::CalmPerson, who, false), native(Fact::KeepTask, who, false);
        if (native<Handle>(Fact::CarOf, who, false)) native(Fact::CarLeave, who, 0, 0);
        else native(Fact::TasksStop, who, 0, 0, 1, 1, 0), native(Fact::Wander, who, -1000.0f, 0);
        native(Fact::PersonFree, &who);
    }
    who = {};
}

void jobs::takeOut(Handle& who, const Now& n) {
    if (exists(who)) {
        if (const Handle in = native<Handle>(Fact::CarOf, who, false)) setPlace(who, placeOf(in) + beside(n.heading) * 2.5f);
        native(Fact::PersonFree, &who);
    }
    who = {};
}

void jobs::showMeters(const char* name, float far) {
    char text[16];
    Text(text) << static_cast<int>(far) << " m";
    showScore(name, text, true);
}

void jobs::light(const Vec& where, int r, int g, int b) {
    for (int i = 0; i < 5; i++) native(Fact::LightNow, where + Vec{0, 0, 1 + static_cast<float>(i) * 3.5f}, r, g, b, 9.0f, 24.0f);
}

void jobs::Lead::begin() { hadOwn_ = world::waypointAt(own_); }
void jobs::Lead::to(const Vec& where) { goal_ = where, leads_ = true, native(Fact::WaypointSet, where.x, where.y, where.z, 0); }
void jobs::Lead::off() {
    if (Vec now; leads_ && world::waypointAt(now) && (now - goal_).flat() < 20) native(Fact::WaypointOff);
    leads_ = false;
}
void jobs::Lead::end() {
    off();
    if (Vec other; hadOwn_ && !world::waypointAt(other)) native(Fact::WaypointSet, own_.x, own_.y, own_.z, 0);
    hadOwn_ = false;
}

}
