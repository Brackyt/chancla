// Marks on the game's own map.
#include "cars.h"
#include "cast.h"
#include "menu.h"
#include "world.h"

namespace chancla {

int world::markPolice, world::markMine;

namespace {

using namespace world;

struct Mark {
    Handle who;
    int number, kind; // 1: police, 2: ours
};
constinit Mark marks[40] = {};
int count;
uint64_t next_;

bool isMarked(Handle h) {
    for (int i = 0; i < count; i++)
        if (marks[i].who == h) return true;
    return false;
}
void drop(int i) { unmark(marks[i].number), marks[i] = marks[--count]; }

void look(const Now& n) {
    static Near near[24];
    const int found = nearest(Kind::Person, n.place, 350, near, size(near), [&](Thing t) { return t != n.body && t.isOut() && markPolice && cast::isPolice(t); });
    for (int i = 0; i < found && count < size(marks); i++) {
        const Handle h = handleOf(near[i].thing);
        if (!h || isMarked(h) || cast::isOurs(h) || native<bool>(Fact::IsDead, h, true)) continue;
        if (const int number = markOf(h, joaat("blip_style_cop"))) marks[count++] = {h, number, 1};
    }
    if (!markMine) return;
    const Things all(Kind::Person);
    for (int i = 0; i < all.slots() && count < size(marks); i++) {
        const Thing t = all[i];
        if (!t || t == n.body) continue;
        const Handle h = handleOf(t, false);
        if (h && (cast::isOurs(h) || cars::isEscort(h)) && !isMarked(h))
            if (const int number = markOf(h, joaat("blip_style_friendly"))) marks[count++] = {h, number, 2};
    }
}

void frame(const Now& n) {
    if (n.ms < next_) return;
    next_ = n.ms + 600;
    for (int i = 0; i < count; i++) {
        const Mark& m = marks[i];
        const bool isWanted = m.kind == 1 ? markPolice != 0 && exists(m.who) && (placeOf(m.who) - n.place).size() < 420 : markMine != 0 && exists(m.who);
        if (!isWanted || native<bool>(Fact::IsDead, m.who, true)) drop(i--);
    }
    look(n);
}

}

const Power marksPower = {"Marks on the map", [] { return markPolice || markMine || count; }, frame, [] {
                              markPolice = markMine = 0;
                              while (count) drop(count - 1);
                              return true;
                          }};

int world::markOf(Handle who, uint32_t style) { return native<int>(Fact::BlipEntity, style, who, 0, 0, Vec{}, false); }
int world::markPlace(const Vec& where) { return native<int>(Fact::BlipAt, joaat("blip_style_objective"), where); }
bool world::waypointAt(Vec& where) {
    const uint64_t mark = game<uint64_t>(Fact::Waypoint);
    if (!isPointer(mark) || at<uint8_t>(mark + 0x14a) != 0) return false;
    where = {at<float>(mark + 0xd0), at<float>(mark + 0xd4), 0};
    return where.isSane() && (where.x != 0 || where.y != 0);
}
void world::unmark(int mark) {
    if (!mark || !native<bool>(Fact::BlipExists, mark)) return;
    alignas(16) static int number[4];
    number[0] = mark;
    native(Fact::BlipRemove, &number[0]);
}

}
