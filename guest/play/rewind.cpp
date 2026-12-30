#include "menu.h"
#include "toys.h"

namespace chancla {

int toys::rewindReady, toys::rewindSpeed = 2;

namespace {

using namespace toys;

constexpr int samples = 20 * 25, others = 9; // 20 seconds, 25 times a second
constexpr uint64_t every = 40;

struct State {
    Handle who;
    Vec place, angles, velocity;
};
struct Sample {
    uint64_t ms;
    int count;
    State state[1 + others]; // the first is the player, or what the player drives
};
constinit Sample ring[samples] = {};
int newest, stored;
uint64_t sampledAt, clock_; // the clock of the samples stands still while nothing is recorded, as in the pause menu
bool isPlaying;
double playAt; // in ms on the clock of the samples

Sample& sampleAgo(int ago) { return ring[(newest - ago + samples) % samples]; }

void take(State& s, Handle h) { s = {h, placeOf(h), native<Vec>(Fact::Rotation, h, 2), velocityOf(h)}; }

void record(const Now& n) {
    if (n.ms - sampledAt < every) return;
    // Another body or vehicle, or a jump to another place: what was before does not belong to it.
    if (stored && (sampleAgo(0).state[0].who != n.mover() || (sampleAgo(0).state[0].place - n.place).size() > 60)) stored = 0;
    clock_ += n.ms - sampledAt > 4 * every ? every : n.ms - sampledAt;
    sampledAt = n.ms;
    newest = (newest + 1) % samples;
    if (stored < samples) stored++;
    Sample& s = ring[newest];
    s.ms = clock_, s.count = 1;
    take(s.state[0], n.mover());
    static Near around[others];
    const int count = nearest(Kind::Car, n.place, 45, around, others, [&](Thing t) { return t != n.carThing; });
    for (int i = 0; i < count; i++)
        if (const Handle h = handleOf(around[i].thing)) take(s.state[s.count++], h);
}

void put(const State& a, const State& b, float part) {
    const auto between = [&](float x, float y) { return x + turned(y - x) * part; };
    setPlace(b.who, mix(a.place, b.place, part));
    turn(b.who, {between(a.angles.x, b.angles.x), between(a.angles.y, b.angles.y), between(a.angles.z, b.angles.z)}, {});
}

void finish() {
    isPlaying = false;
    // Everything goes on as it was at that moment.
    const Sample& s = sampleAgo(0);
    clock_ = s.ms; // it goes on from here, or the next rewind would wait for all that was taken back
    for (int i = 0; i < s.count; i++)
        if (exists(s.state[i].who)) setVelocity(s.state[i].who, s.state[i].velocity);
    say("Rewind", "and go");
}

void play(const Now& n) {
    playAt -= static_cast<double>(n.seconds) * 1000 * rewindSpeed;
    while (stored > 2 && static_cast<double>(sampleAgo(1).ms) > playAt) newest = (newest - 1 + samples) % samples, stored--;
    const Sample &late = sampleAgo(0), &early = sampleAgo(1);
    const float part = late.ms > early.ms ? clamp(static_cast<float>((playAt - static_cast<double>(early.ms)) / static_cast<double>(late.ms - early.ms)), 0, 1) : 0;
    for (int i = 0; i < late.count; i++) {
        if (!exists(late.state[i].who)) continue;
        const State* before = nullptr;
        for (int k = 0; k < early.count; k++)
            if (early.state[k].who == late.state[i].who) before = &early.state[k];
        put(before ? *before : late.state[i], late.state[i], part);
    }
    showScore("Rewind", most(0.0f, static_cast<float>(stored - 3) * static_cast<float>(every) / 1000), " s left", true);
    if (stored <= 3 || late.state[0].who != n.mover()) finish();
}

void frame(const Now& n) {
    if (n.isDead && !isPlaying) return; // so that one can go back to before it
    isPlaying ? play(n) : record(n);
}

}

const Power rewindPower = {"Rewind", [] { return rewindReady != 0; }, frame, [] { return isPlaying = false, stored = 0, rewindReady = 0, true; }};

void toys::rewindChanged() { isPlaying = false, stored = 0; }
void toys::rewindByTap() {
    rewindReady ? rewindNow() : say("Rewind", "switch Remember on first"); // off stays off
}
void toys::rewindNow() {
    if (!rewindReady) return rewindChanged(), rewindReady = 1, say("Rewind", "remembers from now on. Press again to go back");
    if (isPlaying) return finish();
    if (powers::now().isDead) return say("Rewind", "it does not bring you back to life");
    if (stored < 10) return say("Rewind", "nothing to go back to yet");
    isPlaying = true;
    playAt = static_cast<double>(sampleAgo(0).ms);
}

void toys::tellRewind(int, Text& out) { if (!rewindReady) return void(out << "Start remembering");
    isPlaying ? out << "Stop here" : (out.tenths(static_cast<float>(stored) * static_cast<float>(every) / 1000) << " s kept"); }

}
