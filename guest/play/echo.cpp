#include "menu.h"
#include "toys.h"

namespace chancla {

namespace {

constexpr int layers = 4, samples = 750; // 30 seconds each
constexpr uint64_t every = 40;

struct Step { Vec place, angles; };
struct Layer {
    uint64_t model;
    int count;
    Handle car;
    Step step[samples];
};
constinit Layer layer[layers] = {};
int recording = -1, used;
uint64_t startedAt, recordedAt;

void start(uint64_t ms) { startedAt = ms; }

void came(Handle h, int which) {
    if (!h) return;
    if (which >= used || layer[which].car) return remove(h);
    layer[which].car = h;
    keep(h);
    native(Fact::CarEngine, h, true, true, false);
    start(nowMs());
}

void endRecording() {
    Layer& l = layer[recording];
    const int which = recording;
    recording = -1;
    if (l.count < 25) return say("Echo", "too short");
    used = which + 1;
    const Step& first = l.step[0];
    maker::add({.kind = Kind::Car, .model = l.model, .place = first.place + Vec{0, 0, 0.2f}, .heading = first.angles.z, .tag = which, .done = came});
    say("Echo", used, " of 4. Do something beside it");
}

void record(const Now& n) {
    Layer& l = layer[recording];
    if (!n.car || n.carThing.model() != l.model) return endRecording();
    if (n.ms - recordedAt >= every) {
        recordedAt = n.ms;
        l.step[l.count++] = {n.carThing.place(), native<Vec>(Fact::Rotation, n.car, 2)};
    }
    showScore("Echo records", static_cast<float>(l.count) * static_cast<float>(every) / 1000, " s", true);
    if (l.count == samples) endRecording();
}

void play(const Now& n) {
    int longest = 0;
    for (int i = 0; i < used; i++) longest = most(longest, layer[i].count);
    if (!longest) return;
    const float t = static_cast<float>(n.ms - startedAt) / static_cast<float>(every);
    if (t > static_cast<float>(longest) + 25 && recording < 0) return start(n.ms); // from the beginning
    for (int i = 0; i < used; i++) {
        Layer& l = layer[i];
        if (!l.car) continue;
        if (!exists(l.car)) { l.car = {}; continue; }
        const int k = static_cast<int>(t);
        if (k + 1 >= l.count) {
            hold(l.car, false);
            continue;
        }
        const Step &a = l.step[k], &b = l.step[k + 1];
        const float part = t - static_cast<float>(k);
        const Vec v = (b.place - a.place) * (1000.0f / static_cast<float>(every)), to = mix(a.place, b.place, part);
        const auto between = [&](float x, float y) { return x + turned(y - x) * part; };
        // As solid as a real one: it has the right speed, and is only put back in its place when it was pushed out of it.
        if ((thingOf(l.car).place() - to).size() > 0.35f) setPlace(l.car, to);
        turn(l.car, {between(a.angles.x, b.angles.x), between(a.angles.y, b.angles.y), between(a.angles.z, b.angles.z)}, v);
    }
}

void clear() {
    recording = -1;
    maker::cancel(came);
    for (int i = 0; i < layers; i++) {
        if (layer[i].car && layer[i].car != powers::now().car) remove(layer[i].car);
        layer[i].car = {}, layer[i].count = 0;
    }
    used = 0;
}

}

const Power echoPower = {"Echo", [] { return recording >= 0 || used > 0; }, [](const Now& n) {
                             if (recording >= 0) record(n);
                             if (used) play(n);
                         },
                         [] { return clear(), true; }};

void toys::echo() {
    const Now& n = powers::now();
    if (recording >= 0) return endRecording();
    if (!n.car) return say("Echo", "get into a vehicle first");
    if (used == layers) return say("Echo", "four are there, clear them first");
    recording = used;
    Layer& l = layer[used];
    l.model = n.carThing.model(), l.count = 0, l.car = {};
    recordedAt = 0;
    start(n.ms); // the others begin again, so that everything fits together
    say("Echo", "drive, then press again");
}
void toys::echoTogether() {
    if (!used) return say("Echo", "record one first");
    start(nowMs()), say("Echo", "all together");
}
void toys::echoClear() { clear(), say("Echo", "gone"); }
void toys::tellEcho(int, Text& out) { recording >= 0 ? out << "Stop" : out << used << " of 4"; }

}
