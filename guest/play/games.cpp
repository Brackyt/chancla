// Against the clock and against oneself: a race through the streets, points for drifting and for stunts, the top speed.
#include "make.h"
#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::driftPoints, toys::stuntPoints, toys::speedTop, toys::raceLength = 10;

namespace {

using namespace toys;

// ---------------------------------------------------------------- the race. Each gate is looked for when the one before is reached
class Race {
public:
    void begin(const Now& n) {
        if (!n.isDriving) return say("Race", "sit at the wheel first");
        if (n.inMission) return say("Race", "not during a mission");
        end();
        isOn_ = true, reached_ = tries_ = 0, way_ = 0, before_ = n.place, heading_ = n.heading, startAt_ = n.ms + 3500, hasGate_ = false;
        say("Race", "get ready");
    }
    void frame(const Now& n) {
        if (!isOn_) return;
        if (!n.car || n.isDead || n.inScene) return say("Race", "over"), end();
        if (!hasGate_ && !findGate()) return;
        show(n);
        if (n.ms < startAt_) {
            if (held_ && held_ != n.car) hold(held_, false); // changed the vehicle while waiting
            hold(n.car, true), held_ = n.car;
            return showScore("Go in", static_cast<float>(startAt_ - n.ms) / 1000, " s", true);
        }
        if (held_) hold(held_, false), held_ = {}, say("Race", "go");
        const float time = static_cast<float>(n.ms - startAt_) / 1000;
        char text[24];
        Text(text) << reached_ << " / " << raceLength;
        showScore("Time", time, " s", true), showScore("Gate", text), showScore("To the gate", (gate_ - n.place).flat(), " m");
        if ((gate_ - n.place).flat() > 13 || size(gate_.z - n.place.z) > 14) return;
        way_ += (gate_ - before_).flat(), before_ = gate_, hasGate_ = false, tries_ = 0;
        if (++reached_ < raceLength) return;
        const float mean = way_ / most(time, 0.1f) * 3.6f;
        if (isRecord(bestRace, mean)) celebrate("New record", mean, " km/h on average");
        else celebrate("Finished", time, " s");
        end();
    }
    void end() {
        isOn_ = false, hasGate_ = false;
        maker::cancel(came);
        if (held_) hold(held_, false), held_ = {};
        if (mark_) world::unmark(mark_), mark_ = 0;
        if (exists(arch)) remove(arch);
        arch = {};
    }
    bool isOn() const { return isOn_; }

private:
    static void came(Handle h, int) {
        if (!h) return;
        if (exists(arch)) remove(arch);
        arch = h;
        native(Fact::Collision, h, false, true, false), hold(h, true);
    }
    bool findGate() {
        // A road that goes on from here, not too sharp around the corner. Every frame one more try, wider each time.
        const float wide = 0.6f + static_cast<float>(tries_) * 0.12f, angle = heading_ + (chance() * 2 - 1) * least(wide, pi);
        const Vec wish = before_ + ahead(angle) * (170 + chance() * 130);
        alignas(16) static Vec place;
        alignas(16) static float heading[4];
        place = {}, heading[0] = 0;
        const bool isRoad = native<bool>(Fact::RoadNear, wish, &place, &heading[0], 1, 3.0f, false) && place.isSane() && (place.x != 0 || place.y != 0);
        const float far = (place - before_).flat();
        if (!isRoad || far < 90 || far > 420) {
            if (++tries_ < 60) return false;
            return say("Race", "no road goes on from here"), end(), false;
        }
        gate_ = place, heading_ = headingOf(place - before_), hasGate_ = true;
        if (mark_) world::unmark(mark_);
        mark_ = world::markPlace(gate_);
        constexpr uint64_t archModel = 0x57b87bd03a369d20;
        if (exists(arch)) setPlace(arch, gate_), turn(arch, {0, 0, heading_}, {});
        else if (known(Fact::ThingMake)) maker::add({.kind = Kind::Object, .model = archModel, .place = gate_, .heading = heading_, .done = came});
        return true;
    }
    void show(const Now& n) {
        const float pulse = 0.6f + 0.4f * sine(static_cast<float>(n.ms % 100000) / 160);
        for (int i = 0; i < 6; i++) native(Fact::LightNow, gate_ + Vec{0, 0, 1 + static_cast<float>(i) * 3.5f}, 255, 170, 30, 9.0f, 26.0f * pulse);
        if (exists(arch) && (placeOf(arch) - gate_).size() > 3) setPlace(arch, gate_), turn(arch, {0, 0, heading_}, {});
    }

    static inline constinit Handle arch = {};
    Handle held_ = {};
    bool isOn_ = false, hasGate_ = false;
    int reached_ = 0, tries_ = 0, mark_ = 0;
    float way_ = 0, heading_ = 0;
    Vec before_, gate_;
    uint64_t startAt_ = 0;
};
constinit Race course = {};

// ---------------------------------------------------------------- drifting
float points, chain;
uint64_t slidAt;
void endDrift() {
    if (points >= 100) isRecord(bestDrift, points) ? celebrate("New record", points, " drift points") : celebrate("Drift", points, " points");
    points = chain = 0;
}
void driftFrame(const Now& n) {
    if (!driftPoints || !n.isDriving) return void(points = chain = 0);
    const Vec f = n.carThing.forward(), v = n.velocity;
    const float speed = v.flat(), along = (v.x * f.x + v.y * f.y) / most(speed * f.flat(), 0.1f), height = native<float>(Fact::HeightAbove, n.car, false);
    const float angle = along > 0.05f ? angleOf(along, root(1 - along * along)) : 0;
    if (speed > 7 && angle > 0.22f && height < 1.9f) {
        chain += n.gameSeconds, slidAt = n.ms;
        points += least(angle, 1.2f) * speed * n.gameSeconds * 6 * (1 + least(chain, 10.0f) * 0.2f); // the longer, the more it counts
    } else if (points && n.ms - slidAt > 1300) {
        return endDrift();
    }
    if (points > 20) showScore("Drift", points, "", true);
}

// ---------------------------------------------------------------- stunts
float air, rolled, turnedRound, highest;
void stuntFrame(const Now& n) {
    if (!stuntPoints || !n.isDriving) return void(air = 0);
    const float height = native<float>(Fact::HeightAbove, n.car, false);
    if (height > 2.2f) {
        const Vec spin = native<Vec>(Fact::Spin, n.car);
        air += n.gameSeconds, highest = most(highest, height);
        rolled += Vec{spin.x, spin.y, 0}.size() * n.gameSeconds, turnedRound += size(spin.z) * n.gameSeconds;
        if (air > 0.6f) showScore("Air", air, " s", true);
        return;
    }
    if (air > 0.6f) {
        const auto flips = static_cast<int>(rolled / (2 * pi) + 0.25f), spins = static_cast<int>(turnedRound / (2 * pi) + 0.25f);
        const bool isGood = n.carThing.up().z > 0.5f;
        const float all = isGood ? air * 100 + highest * 10 + static_cast<float>(flips) * 500 + static_cast<float>(spins) * 300 : 0;
        if (!isGood) say("Stunt", "not on its wheels");
        else if (all > 120) isRecord(bestStunt, all) ? celebrate("New record", all, " stunt points") : celebrate(flips ? "Flip" : spins ? "Spin" : "Jump", all, " points");
    }
    air = rolled = turnedRound = highest = 0;
}

float top;
uint64_t topAt;
void speedFrame(const Now& n) {
    if (top > 0 && (!speedTop || !n.car || n.ms - topAt > 1500)) isRecord(bestSpeed, top); // kept once it does not get faster any more
    if (!speedTop || !n.car) return void(top = 0);
    const float now = n.velocity.size() * 3.6f;
    if (now > top) top = now, topAt = n.ms;
    showScore("Speed", now, " km/h", true), showScore("Top", top, " km/h");
}

bool isOn() { return course.isOn() || driftPoints || stuntPoints || speedTop; }

}

const Power gamesPower = {"Games", isOn, [](const Now& n) { course.frame(n), driftFrame(n), stuntFrame(n), speedFrame(n); },
                          [] { return course.end(), driftPoints = stuntPoints = speedTop = 0, points = chain = air = top = 0, true; }};

void toys::race() {
    if (course.isOn()) return course.end(), say("Race", "over");
    course.begin(powers::now());
}
void toys::tellRace(int, Text& out) { out << (course.isOn() ? "running" : "start"); }

}
