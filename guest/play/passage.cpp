// Doors and gates that are no obstacle: whatever of them is near lets the player through, and is solid again behind them.
// And single ones that open for good: the nearest door or gate, and the doors of bank vaults.
#include "catalog.h"
#include "menu.h"
#include "things.h"
#include "world.h"

namespace chancla {

int world::openDoors;

namespace {

using namespace world;

struct Door { Handle h; uint32_t id; bool isTold; };
constinit Door soft[24] = {};
int count;
uint64_t next_;

// What the game keeps about a door or a gate, and the state of its lock and its leaf. Nothing for all other things.
uint64_t partOf(Thing t) {
    const uint64_t part = t && known(Fact::DoorPart) ? routine<uint64_t(uint32_t)>(Fact::DoorPart)(t.id()) : 0;
    return isPointer(part) ? part : 0;
}
void tellDoor(const char* what, Thing t) {
    const uint64_t part = partOf(t), state = part ? at<uint64_t>(part + 0x40) : 0;
    char room[90];
    Text line(room);
    line.hex(t.model()) << (part ? ", a door" : ", no door");
    if (isPointer(state)) line << ", kind " << at<uint16_t>(state + 0x20) << ", lock ", line.hex(at<uint32_t>(state + 0x34));
    report(what, room);
}

// From the player to the nearest side of its box. The place of a wide gate can be far from where one stands in front of it.
float wayTo(const Now& n, Thing t) {
    const Vec d = n.place - t.place(), low = t.low(), high = t.high();
    const auto beyond = [](float at, float from, float to) { return at < from ? from - at : at > to ? at - to : 0; };
    const auto along = [&](const Vec& axis) { return d.x * axis.x + d.y * axis.y + d.z * axis.z; };
    return Vec{beyond(along(t.right()), low.x, high.x), beyond(along(t.forward()), low.y, high.y), beyond(along(t.up()), low.z, high.z)}.size();
}
constexpr float widest = 14; // from the place of a gate to its far end

// By its name, which is asked once for each thing that comes near.
struct Seen { uint32_t id; bool isDoor; };
Seen seen[64];
int seenNext;
bool isNamedSo(Thing t) {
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

void soften(const Door& d) { native(Fact::Collision, d.h, false, true, false); }
void harden(int i) {
    if (exists(soft[i].h)) native(Fact::Collision, soft[i].h, true, true, false), native(Fact::AlphaEnd, soft[i].h);
    soft[i] = soft[--count];
}

// ---- opening
// mint_door_vault_: 01a, 01b, 02a, 02b, 03a, 03b, left and right as far as there are both, and 04a
constexpr uint64_t vaults[] = {0x282240104f130b51, 0x6019027016986fc1, 0x88f8e77793317ce0, 0xee9320a659dc5f42, 0xb905e4442e4ce47f, 0x35b017bfd2270403,
                               0x2167a5e9e590c6ec, 0x593d0f01f431b29b, 0x2297531653899c58, 0xebcc816b989ea5c7, 0x8a9cfb3f9c0ea775};
struct Opening { const char* what; const char* code; uint64_t door, lookAt; int tries; };
constinit Opening opening = {};
void unlock(uint64_t door) {
    // Whoever may lock a door has a layer of their own on it. In each: what is on, something else, and what is off whatever the others say.
    uint32_t open[3] = {0, 0, 1};
    if (have<Fact::DoorState, Fact::DoorLayer>()) {
        const Calling calling(Fact::DoorLayer);
        const Locked lock;
        const uint64_t state = routine<uint64_t(uint64_t)>(Fact::DoorState)(door);
        if (isPointer(state))
            for (uint32_t layer = 0; layer <= 10; layer++) routine<void(uint64_t, uint32_t, uint32_t*, uint32_t)>(Fact::DoorLayer)(state, layer, open, 1);
    }
    native(Fact::DoorLock, door, false, 0, 0, 1), native(Fact::DoorLock, door, true, 0, 0, 1); // the two of the scripts
}
void swing(const Now& n) { // to one side, and to the other when it does not
    constexpr int atOnce = 7;
    opening.lookAt = n.ms + 1500;
    native(Fact::DoorOpen, opening.door, opening.tries++ % 2 ? -1.0f : 1.0f, false, atOnce);
}
void openingFrame(const Now& n) {
    Opening& o = opening;
    if (!o.door || n.ms < o.lookAt) return;
    if (!native<bool>(Fact::DoorClosed, o.door)) return o.door = 0, say(o.what, "open");
    if (o.tries < 2) return swing(n);
    o.door = 0, problem(o.code, o.what, "the door stays shut");
}
// The nearest one that is still shut. Some have two halves.
void openNearest(const char* what, const char* code, const char* none, float reach, bool (*isWanted)(Thing)) {
    const Now& n = powers::now();
    static Near near[12];
    const int found = nearest(Kind::Object, n.place, reach + widest, near, size(near), [&](Thing t) { return isWanted(t) && wayTo(n, t) < reach; });
    if (!found) return say(what, none);
    uint64_t best = 0;
    float bestWay = reach;
    Thing which;
    for (int i = 0; i < found; i++) {
        const float way = wayTo(n, near[i].thing);
        const Handle h = way < bestWay ? handleOf(near[i].thing) : Handle{};
        const uint64_t door = h ? native<uint64_t>(Fact::DoorOf, h) : 0;
        if (door && native<bool>(Fact::DoorClosed, door)) best = door, bestWay = way, which = near[i].thing;
    }
    if (!best) return say(what, "is open already");
    tellDoor("door: to open: ", which);
    opening = {what, code, best, 0, 0};
    unlock(best), swing(n);
    tellDoor("door: unlocked: ", which);
    say(what, "opening");
}

void frame(const Now& n) {
    openingFrame(n);
    if (n.ms < next_) return;
    next_ = n.ms + 200;
    const float reach = n.car ? 6 + n.velocity.size() * 0.5f : 2.5f;
    for (int i = 0; i < count; i++) {
        Door& d = soft[i];
        if (!openDoors || !exists(d.h) || wayTo(n, thingOf(d.h)) > reach + 3) {
            harden(i--);
        } else if (known(Fact::CollisionIsOff) && !native<bool>(Fact::CollisionIsOff, d.h)) { // the game made it solid again
            if (!d.isTold) d.isTold = true, tellDoor("door: was solid again: ", thingOf(d.h));
            soften(d);
        }
    }
    if (!openDoors) return;
    static Near near[10];
    const int found = nearest(Kind::Object, n.place, reach + widest, near, size(near), [&](Thing t) { return wayTo(n, t) < reach && (partOf(t) || isNamedSo(t)); });
    for (int i = 0; i < found && count < size(soft); i++) {
        bool isNew = true;
        for (int k = 0; k < count; k++) isNew = isNew && soft[k].id != near[i].thing.id();
        const Handle h = isNew ? handleOf(near[i].thing) : Handle{};
        if (!h) continue;
        soft[count] = {h, near[i].thing.id(), false};
        soften(soft[count++]), native(Fact::Alpha, h, 90, false);
        tellDoor("door: lets you through: ", near[i].thing);
    }
}

}

const Power passagePower = {"Open doors", [] { return openDoors || count || opening.door; }, frame, [] {
                                openDoors = 0, opening = {};
                                while (count) harden(count - 1);
                                return true;
                            }};

// What stands here, for the log: also the things that are not taken for a door.
void world::openDoorsChanged() {
    if (!openDoors) return;
    const Now& n = powers::now();
    static Near near[8];
    const int found = nearest(Kind::Object, n.place, 8 + widest, near, size(near), [&](Thing t) { return wayTo(n, t) < 8 && t.high().z - t.low().z > 0.8f; });
    for (int i = 0; i < found; i++) tellDoor("door: near: ", near[i].thing);
}
void world::openDoor() {
    openNearest("Door or gate", "D2", "none within 15 m", 15, [](Thing t) { return partOf(t) != 0; });
}
void world::openVault() {
    openNearest("Bank vault", "D1", "go near one first, within 25 m", 25, [](Thing t) {
        for (const uint64_t v : vaults)
            if (v == t.model()) return true;
        return false;
    });
}

}
