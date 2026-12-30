// Doors and gates that are no obstacle: whatever of them is near lets the player through, and is solid again behind them.
// And the doors of bank vaults, which open for good.
#include "catalog.h"
#include "menu.h"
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

// ---- the vault
// mint_door_vault_: 01a, 01b, 02a, 02b, 03a, 03b, left and right as far as there are both, and 04a
constexpr uint64_t vaults[] = {0x282240104f130b51, 0x6019027016986fc1, 0x88f8e77793317ce0, 0xee9320a659dc5f42, 0xb905e4442e4ce47f, 0x35b017bfd2270403,
                               0x2167a5e9e590c6ec, 0x593d0f01f431b29b, 0x2297531653899c58, 0xebcc816b989ea5c7, 0x8a9cfb3f9c0ea775};
uint64_t vault, lookAt;
int tries;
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
    lookAt = n.ms + 1500;
    native(Fact::DoorOpen, vault, tries++ % 2 ? -1.0f : 1.0f, false, atOnce);
}
void vaultFrame(const Now& n) {
    if (!vault || n.ms < lookAt) return;
    if (!native<bool>(Fact::DoorClosed, vault)) return vault = 0, say("Bank vault", "open");
    if (tries < 2) return swing(n);
    vault = 0, problem("D1", "Bank vault", "the door stays shut");
}

void frame(const Now& n) {
    vaultFrame(n);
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

const Power passagePower = {"Open doors", [] { return openDoors || count || vault; }, frame, [] {
                                openDoors = 0, vault = 0;
                                while (count) harden(count - 1);
                                return true;
                            }};

void world::openVault() {
    const Now& n = powers::now();
    static Near near[4];
    const int found = nearest(Kind::Object, n.place, 25, near, size(near), [](Thing t) {
        for (const uint64_t v : vaults)
            if (v == t.model()) return true;
        return false;
    });
    if (!found) return say("Bank vault", "go near one first, within 25 m");
    // Some have two halves. The nearest one that is still shut.
    for (int i = 0; i < found; i++) {
        const Handle h = handleOf(near[i].thing);
        const uint64_t door = h ? native<uint64_t>(Fact::DoorOf, h) : 0;
        if (!door || !native<bool>(Fact::DoorClosed, door)) continue;
        vault = door, tries = 0;
        unlock(door), swing(n);
        return say("Bank vault", "opening");
    }
    say("Bank vault", "is open already");
}

}
