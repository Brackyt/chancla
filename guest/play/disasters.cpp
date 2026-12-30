// An earthquake, a hurricane, and a night in which everything is allowed.
#include "cast.h"
#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

int world::quake, world::hurricane, world::purge;
constexpr const char* const world::quakeNames[] = {"Off", "Light", "Strong", "The big one"};

namespace {

using namespace world;

float either() { return chance() * 2 - 1; } // -1 to 1

// The nearest vehicles and people of the street, for what happens to all of them.
template <class Do> void shakeAll(const Now& n, Kind kind, float reach, int most_, Do what) {
    static Near near[14];
    const int found = nearest(kind, n.place, reach, near, least(most_, static_cast<int>(size(near))), [&](Thing t) { return t != n.carThing && t != n.body && (kind == Kind::Car || t.isOut()); });
    for (int i = 0; i < found; i++)
        if (const Handle h = handleOf(near[i].thing); h && !cast::isOurs(h) && (kind == Kind::Car || !native<Handle>(Fact::CarOf, h, false))) what(h);
}

// ---------------------------------------------------------------- the earth
class Quake {
public:
    void frame(const Now& n) {
        if (!quake) return end();
        isOn_ = true;
        const auto strong = static_cast<float>(quake);
        if (n.ms >= shakeAt_) shakeAt_ = n.ms + 250, jolt(0.5f * strong);
        if (n.ms < pushAt_) return;
        pushAt_ = n.ms + 180 + static_cast<uint64_t>(chance() * 220);
        shakeAll(n, Kind::Car, 60, 12, [&](Handle h) {
            if (chance() > 0.45f) return;
            native(Fact::Wake, h);
            setVelocity(h, velocityOf(h) + Vec{either() * 0.8f * strong, either() * 0.8f * strong, chance() * 1.3f * strong});
            native(Fact::SetSpin, h, Vec{either() * 0.35f * strong, either() * 0.35f * strong, either() * 0.3f * strong});
        });
        shakeAll(n, Kind::Person, 35, 8, [&](Handle h) { if (chance() < 0.05f * strong) knockOver(h); });
        if (n.isDriving && chance() < 0.4f) setVelocity(n.car, n.velocity + Vec{either() * 0.4f * strong, either() * 0.4f * strong, chance() * 0.6f * strong});
        if (blackout || chance() > 0.25f) return;
        areLightsOut_ = !areLightsOut_, native(Fact::CityLightsOff, areLightsOut_); // they flicker
    }
    void end() {
        if (areLightsOut_ && !blackout) native(Fact::CityLightsOff, false);
        areLightsOut_ = isOn_ = false, shakeAt_ = pushAt_ = 0;
    }
    bool isOn() const { return isOn_; }

private:
    bool isOn_ = false, areLightsOut_ = false;
    uint64_t shakeAt_ = 0, pushAt_ = 0;
};
constinit Quake quakes = {};

// ---------------------------------------------------------------- the wind
class Storm {
public:
    void frame(const Now& n) {
        if (!hurricane || n.inScene) return end();
        if (!isOn_) {
            isOn_ = true, weatherBefore_ = weather, windBefore_ = windSpeed, way_ = chance() * 2 * pi;
            weather = theHurricane, weatherChanged(), windSpeed = fastest, windChanged();
        }
        way_ += 0.06f * n.gameSeconds;
        const float t = static_cast<float>(n.ms % 1000000) / 1000, gust = clamp(0.55f + 0.35f * sine(t * 0.7f) + 0.25f * sine(t * 1.9f), 0, 1);
        const Vec wind = ahead(way_);
        if (n.ms >= pushAt_) {
            pushAt_ = n.ms + 120;
            const auto push = [&](Handle h, float how, float most_) {
                const Vec v = velocityOf(h);
                if (v.dot(wind) < most_ * gust) native(Fact::Wake, h), setVelocity(h, v + wind * (how * gust) + Vec{0, 0, gust > 0.8f ? how * 0.5f : 0});
            };
            shakeAll(n, Kind::Car, 65, 12, [&](Handle h) { push(h, 1.5f, 18); });
            shakeAll(n, Kind::Person, 40, 8, [&](Handle h) {
                if (gust > 0.75f && chance() < 0.12f) knockOver(h);
                if (gust > 0.6f) push(h, 1.2f, 12);
            });
            if (n.car && !player::godMode) push(n.car, 0.35f, 10);
        }
        if (n.ms < flashAt_) return;
        if (flashAt_) {
            const Vec to = n.place + ahead(chance() * 2 * pi) * (40 + chance() * 50);
            float ground;
            native(Fact::Flash);
            if (surfaceBelow(to + Vec{0, 0, 40}, ground)) native(Fact::Explode, Vec{to.x, to.y, ground}, 33, 0, 1.0f, true, false, 0.5f);
        }
        flashAt_ = n.ms + 5000 + static_cast<uint64_t>(chance() * 6000);
    }
    // Only what is still as it was made here goes back.
    void end() {
        if (!isOn_) return;
        isOn_ = false, flashAt_ = pushAt_ = 0;
        if (weather == theHurricane) weather = weatherBefore_, weatherChanged();
        if (windSpeed == fastest) windSpeed = windBefore_, windChanged();
    }
    bool isOn() const { return isOn_; }

private:
    static constexpr int theHurricane = 15, fastest = 60; // in the list of the weathers; m/s
    bool isOn_ = false;
    int weatherBefore_ = 0, windBefore_ = 0;
    float way_ = 0;
    uint64_t pushAt_ = 0, flashAt_ = 0;
};
constinit Storm storm = {};

// ---------------------------------------------------------------- the night
class Night {
public:
    void frame(const Now& n) {
        if (!purge) return end();
        if (!isOn_) {
            isOn_ = true;
            wasRiot_ = riot, wasBlackout_ = blackout, wasNever_ = player::neverWanted;
            riot = blackout = player::neverWanted = 1, zombies = 0;
            int h, m;
            readClock(h, m);
            if (h > 5 && h < 22) setClock(23, 0);
            squadAt_ = n.ms + 25000, sirenAt_ = 0;
            say("Purge night", "everything is allowed until you switch it off");
        }
        if (n.ms >= sirenAt_) { // the alarms of the parked cars are its sirens
            sirenAt_ = n.ms + 9000;
            shakeAll(n, Kind::Car, 70, 5, [&](Handle h) { native(Fact::CarAlarm, h, true); });
        }
        if (n.ms < squadAt_ || n.isDead || n.inMission || n.inScene) return;
        squadAt_ = n.ms + 60000;
        const int size_ = squadSize, kind = squadKind;
        squadSize = 4, squadKind = static_cast<int>(chance() * 1.99f), hasSent_ = true;
        callSquad();
        squadSize = size_, squadKind = kind;
    }
    void end() {
        if (!isOn_) return;
        isOn_ = false, riot = wasRiot_, blackout = wasBlackout_, player::neverWanted = wasNever_;
        if (hasSent_) endSquad();
        hasSent_ = false;
        if (powers::hasBody()) shakeAll(powers::now(), Kind::Car, 90, 14, [&](Handle h) { native(Fact::CarAlarm, h, false); });
    }
    bool isOn() const { return isOn_; }

private:
    bool isOn_ = false, hasSent_ = false;
    int wasRiot_ = 0, wasBlackout_ = 0, wasNever_ = 0;
    uint64_t squadAt_ = 0, sirenAt_ = 0;
};
constinit Night night = {};

}

const Power disastersPower = {"Disasters", [] { return quake || hurricane || purge || quakes.isOn() || storm.isOn() || night.isOn(); },
                              [](const Now& n) {
                                  if (quake || quakes.isOn()) quakes.frame(n);
                                  if (hurricane || storm.isOn()) storm.frame(n);
                                  if (purge || night.isOn()) night.frame(n);
                              },
                              [] {
                                  quake = hurricane = purge = 0;
                                  quakes.end(), storm.end(), night.end();
                                  return true;
                              }};

}
