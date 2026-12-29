// Doors and gates that are no obstacle: whatever of them is near lets the player through, and is solid again behind them.
#include "catalog.h"
#include "things.h"
#include "world.h"

namespace chancla {

int world::openDoors;

namespace {

using namespace world;

struct Door { Handle h; uint32_t id; };
constinit Door soft[24] = {};
int count;
uint64_t next_;

// Asked once for each thing that comes near.
struct Seen { uint32_t id; bool isDoor; };
Seen seen[64];
int seenNext;
bool isDoor(Thing t) {
    static int doors = -1, gates = -1;
    for (int i = 0; doors < 0 && i < objects.groupCount; i++) {
        const char* const g = tables::pool + objects.groups[i];
        if (g[0] == 'D' && g[1] == 'o') doors = i;
        if (g[0] == 'F' && g[1] == 'e') gates = i;
    }
    for (const Seen& s : seen)
        if (s.id == t.id()) return s.isDoor;
    const int row = objects.find(t.model());
    const bool is = row >= 0 && (objects.rows[row].group == doors || objects.rows[row].group == gates);
    seen[seenNext] = {t.id(), is}, seenNext = (seenNext + 1) % size(seen);
    return is;
}

void harden(int i) {
    if (exists(soft[i].h)) native(Fact::Collision, soft[i].h, true, true, false), native(Fact::AlphaEnd, soft[i].h);
    soft[i] = soft[--count];
}

void frame(const Now& n) {
    if (n.ms < next_) return;
    next_ = n.ms + 200;
    for (int i = 0; i < count; i++)
        if (!openDoors || !exists(soft[i].h) || (placeOf(soft[i].h) - n.place).size() > 12) harden(i--);
    if (!openDoors) return;
    static Near near[10];
    const int found = nearest(Kind::Object, n.place, n.car ? 11 : 5, near, size(near), [](Thing t) { return isDoor(t); });
    for (int i = 0; i < found && count < size(soft); i++) {
        bool isNew = true;
        for (int k = 0; k < count; k++) isNew = isNew && soft[k].id != near[i].thing.id();
        const Handle h = isNew ? handleOf(near[i].thing) : Handle{};
        if (!h) continue;
        native(Fact::Collision, h, false, true, false), native(Fact::Alpha, h, 90, false);
        soft[count++] = {h, near[i].thing.id()};
    }
}

}

const Power passagePower = {"Open doors", [] { return openDoors || count; }, frame, [] {
                                openDoors = 0;
                                while (count) harden(count - 1);
                                return true;
                            }};

}
