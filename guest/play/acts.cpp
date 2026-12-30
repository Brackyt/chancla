// Animations: anything the people of the city do, done by the player or by those we brought.
#include "cast.h"
#include "catalog.h"
#include "parts.h"

namespace chancla {

namespace {

Handle actor;
uint32_t clip;
uint64_t since;
bool isPlaying;
const char* what = "";

void end() {
    if (isPlaying && exists(actor)) native(Fact::TasksStop, actor, 0, 0, 1, 1, 0);
    clip = 0, isPlaying = false, actor = {};
}

void frame(const Now& n) {
    if (!clip) return;
    if (n.car || n.isDead || n.inScene || (actor && actor != n.player)) return end();
    if (!isPlaying) {
        if (n.ms - since > 6000) return clip = 0, problem("A1", what, "the game did not bring the animation");
        if (!cast::clipReady(clip)) return;
        actor = n.player, isPlaying = true, since = n.ms;
        return cast::playClip(n.player, clip);
    }
    // Whoever wants to walk, walks.
    const Sticks s = pad::sticks();
    if (n.ms - since > 500 && (size(s.leftX) > 0.5f || size(s.leftY) > 0.5f)) end();
}

}

const Power actsPower = {"Animations", [] { return clip != 0; }, frame, [] { return end(), true; }};

bool cast::clipReady(uint32_t dictionary) {
    if (native<bool>(Fact::ClipLoaded, dictionary)) return true;
    native(Fact::ClipAsk, dictionary);
    return false;
}

void cast::playClip(Handle who, uint32_t dictionary, uint32_t clip, int ms) {
    alignas(16) static uint8_t p[0xa0];
    __builtin_memset(p, 0, sizeof p);
    const auto put = [](uint32_t place, auto v) { __builtin_memcpy(p + place, &v, sizeof v); };
    put(0x08, dictionary), put(0x0c, clip), put(0x14, 1.0f), put(0x18, 1.0f), put(0x20, 0.4f), put(0x24, 0.4f), put(0x28, ms), put(0x38, uint64_t{ms < 0}), put(0x50, 0.4f); // over and over, or once
    native(Fact::ClipPlay, who, &p[0]);
}

void cast::act(int row) {
    const Now& n = powers::now();
    if (n.car) return say(moves.name(row), "get out of the vehicle first");
    if (!n.body.isHuman()) return say(moves.name(row), "only as a human");
    if (isPlaying) end();
    clip = static_cast<uint32_t>(moves.rows[row].key), since = n.ms, what = moves.name(row);
    say(what, "the left stick ends it");
}
void cast::stopAct() { end(), say("Animation", "over"); }

constexpr Catalog moves = {"What you do", tables::moveRows, size(tables::moveRows), tables::moveGroups, size(tables::moveGroups), tables::moveMakes, 0,
                           Icon::Play, 5, "Do it", cast::act};

}
