#include "menu.h"
#include "toys.h"

namespace chancla {

int toys::parade;

namespace {

using namespace toys;

constexpr int most_ = 24, rowWide = 4;
constexpr uint32_t danceNames[] = {joaat("ambient@scenarios@stand@dance@techno@high@male_a@average@base"), joaat("ambient@scenarios@stand@dance@hiphop@high@female_a@average@base"),
                                   joaat("ambient@scenarios@stand@cheer@female_a@average@base")};
constexpr uint32_t clipName = joaat("base");

struct Walker {
    Handle who;
    Vec ordered;
    uint64_t next;
    bool isDancing;
};
constinit Walker walkers[most_] = {};
int count;
uint64_t stoodSince, lookAt;

void release(Walker& w) {
    if (!exists(w.who)) return;
    native(Fact::CalmPerson, w.who, false), native(Fact::KeepTask, w.who, false);
    native(Fact::TasksStop, w.who, 0, 0, 1, 1, 0);
    native(Fact::Wander, w.who, -1000.0f, 0);
}

void join(const Now& n) {
    static Near near[3];
    const int found = nearest(Kind::Person, n.place, 9, near, size(near), [&](Thing t) {
        if (t == n.body || !t.isStreet() || !t.isHuman() || !t.isOut()) return false;
        for (int i = 0; i < count; i++)
            if (thingOf(walkers[i].who) == t) return false;
        return true;
    });
    for (int i = 0; i < found && count < most_; i++) {
        const Handle h = handleOf(near[i].thing);
        if (!h || native<Handle>(Fact::CarOf, h, false) || native<bool>(Fact::IsDead, h, true)) continue;
        native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true);
        walkers[count++] = {h, {}, 0, false};
        say("Parade", count, " are with you");
    }
}

void dance(Handle who, uint32_t dictionary) {
    alignas(16) static uint8_t p[0xa0];
    __builtin_memset(p, 0, sizeof p);
    const auto put = [](uint32_t place, auto v) { __builtin_memcpy(p + place, &v, sizeof v); };
    put(0x08, dictionary), put(0x0c, clipName), put(0x10, chance()), put(0x14, 1.0f), put(0x18, 1.0f), put(0x20, 0.5f), put(0x24, 0.5f), put(0x28, -1), put(0x38, uint64_t{1}), put(0x50, 0.5f);
    native(Fact::ClipPlay, who, &p[0]);
}

void frame(const Now& n) {
    if (!parade) {
        if (count) release(walkers[--count]);
        return;
    }
    for (const uint32_t d : danceNames)
        if (!native<bool>(Fact::ClipLoaded, d)) native(Fact::ClipAsk, d);
    if (n.ms > lookAt) lookAt = n.ms + 500, join(n);
    const float pace = n.velocity.flat();
    if (pace > 0.6f) stoodSince = n.ms;
    const bool isParty = n.ms - stoodSince > 1200 && !n.car;
    int orders = 0;
    for (int i = 0; i < count; i++) {
        Walker& w = walkers[i];
        const Vec at = exists(w.who) ? placeOf(w.who) : Vec{};
        if (!exists(w.who) || (at - n.place).size() > 60 || native<bool>(Fact::IsDead, w.who, true)) {
            if (exists(w.who)) release(w);
            walkers[i--] = walkers[--count];
            continue;
        }
        if (orders >= 3 || n.ms < w.next) continue;
        const Vec back = ahead(n.heading) * -(2.2f + static_cast<float>(i / rowWide) * 1.7f), side = beside(n.heading) * ((static_cast<float>(i % rowWide) - 1.5f) * 1.5f);
        const Vec to = n.place + back + side;
        const float far = (to - at).flat();
        if (isParty && far < 3.5f) {
            // Whoever is in place dances until the leader goes on.
            if (!w.isDancing && native<bool>(Fact::ClipLoaded, danceNames[i % size(danceNames)])) dance(w.who, danceNames[i % size(danceNames)]), w.isDancing = true, orders++;
            continue;
        }
        if (w.isDancing && !isParty) native(Fact::TasksStop, w.who, 0, 0, 1, 1, 0), w.isDancing = false;
        if (far < 0.8f || (w.ordered - to).size() < 1) continue;
        native(Fact::GoTo, w.who, to + n.velocity * 0.5f, far > 6 || pace > 5 ? 3.0f : far > 2.5f || pace > 2.4f ? 2.0f : 1.0f, 0);
        w.ordered = to, w.next = n.ms + 380, orders++;
    }
    showScore("Parade", static_cast<float>(count), " people");
}

}

const Power leadPower = {"Parade", [] { return parade || count; }, frame, [] {
                             parade = 0;
                             while (count) release(walkers[--count]);
                             return true;
                         }};

}
