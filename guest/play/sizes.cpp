// Giants and dwarfs. The game has no function for it that anybody knows of. But everything in the world has its three
// directions written on it, each one long, and what is drawn is as large as they are long. The game writes many of them anew
// in each frame, so this is done in each frame too. Only what one sees changes: hits and walls stay as they were.
#include "menu.h"
#include "toys.h"

namespace chancla {

int toys::sizeMe = usualSize, toys::sizeCar = usualSize, toys::sizePeople = usualSize, toys::sizeCars = usualSize, toys::sizeFeet = 1;

namespace {

using namespace toys;

constexpr float reach = 130;
bool isOurs; // something is not as large as it was
int looked, stayed;

bool wantsAny() { return sizeMe != usualSize || sizeCar != usualSize || sizePeople != usualSize || sizeCars != usualSize; }

// How far the middle is above the feet or the wheels.
float below(Thing t, Kind kind) { return kind == Kind::Person ? 1.0f : clamp(-t.low().z, 0.2f, 4); }

// True when it still had the size from the frame before.
bool stretch(Thing t, Kind kind, float to) {
    const Vec axes[] = {t.right(), t.forward(), t.up()};
    float is[3];
    for (int i = 0; i < 3; i++) {
        is[i] = axes[i].size();
        if (!(is[i] > 0.05f && is[i] < 20)) return false; // nothing that we understand
    }
    if (size(is[2] - to) < 0.002f && size(is[0] - to) < 0.002f && size(is[1] - to) < 0.002f) return true;
    for (int i = 0; i < 3; i++) {
        const Vec v = axes[i] * (to / is[i]);
        const uint64_t at = t.address() + 0x40 + 0x10 * static_cast<uint64_t>(i);
        putAt(at, v.x), putAt(at + 4, v.y), putAt(at + 8, v.z);
    }
    // Otherwise a giant would stand in the ground up to the knees, and a dwarf in the air.
    const uint64_t up = t.address() + 0x78;
    if (sizeFeet) putAt(up, at<float>(up) + (to - is[2]) * below(t, kind));
    return false;
}

float part(int percent) { return static_cast<float>(percent) / 100; }

void all(const Now& n, Kind kind, float mine, float others) {
    const Thing own = kind == Kind::Car ? n.carThing : n.body;
    const Things list(kind);
    for (int i = 0; i < list.slots(); i++) {
        const Thing t = list[i];
        if (!t || (kind == Kind::Person && !t.isOut())) continue;
        const float to = t == own ? mine : others;
        if (to == 1 && size(t.up().size() - 1) < 0.002f) continue;
        if (to != 1 && (t.place() - n.place).size() > reach) continue;
        const bool isStill = stretch(t, kind, to);
        if (t == own && to != 1) looked++, stayed += isStill;
    }
}

void frame(const Now& n) {
    if (!wantsAny() && !isOurs) return;
    isOurs = wantsAny();
    all(n, Kind::Person, part(sizeMe), part(sizePeople));
    all(n, Kind::Car, part(sizeCar), part(sizeCars));
    if (looked < 300) return;
    static bool isTold;
    if (!isTold) isTold = true, report("size: frames of 300 in which it was still there: ", "", stayed);
    looked = stayed = 0;
}

}

const Power sizesPower = {"Sizes", [] { return wantsAny() || isOurs; }, frame, [] {
                              sizeMe = sizeCar = sizePeople = sizeCars = usualSize;
                              if (isOurs && powers::hasBody()) frame(powers::now());
                              return true;
                          }};

}
