#include "menu.h"
#include "world.h"

namespace chancla {

int world::hour = 12, world::minute, world::stopClock, world::timeSpeed, world::weather, world::windSpeed, world::wet, world::water, world::blackout, world::gameSpeed = 100;
constexpr const char* const world::weatherNames[] = {"The game decides", "Sunny", "Clouds", "Overcast", "Dark clouds", "Mist", "Fog", "Thick fog", "Sea fog", "Drizzle", "Shower", "Rain", "Heavy rain",
                                                     "Thunderstorm", "Tropical storm", "Hurricane", "Sandstorm"};
constexpr const char* const world::timeSpeedNames[] = {"Normal", "Real time", "A day in 2 minutes", "A day in 30 seconds", "Slow"};

namespace {

using namespace world;

constexpr uint32_t keys[] = {0, 0x614a1f91, 0x30fdaf5c, 0xbb898d2d, 0x19d4f1d9, 0x5974e8e5, 0xd61bde01, 0x6563ba05, 0xaeb5ce91, 0x995c7f44, 0xe72679d5, 0x54a69840, 0xc989b7ca, 0x7c1c4a13, 0x06695aa4,
                             0x320d0951, 0xb17f6111};
constexpr int clockSpeeds[] = {5000, 60000, 83, 21, 20000}, normalClock = 5000;

bool wasClock, wasBlackout, wasSpeed, wasWind, wasWet, wasWater, wasWeather;
uint64_t again, clockAgain, slowUntil;
float slowTo = 1;

bool isOn() { return stopClock || timeSpeed || blackout || gameSpeed != 100 || windSpeed || water || slowUntil || wasClock || wasBlackout || wasSpeed || wasWind || wasWater; }

void frame(const Now& n) {
    const bool isSlow = n.ms < slowUntil;
    if (!isSlow) slowUntil = 0;
    const float speed = isSlow ? least(slowTo, static_cast<float>(gameSpeed) / 100) : static_cast<float>(gameSpeed) / 100;
    if (speed < 0.995f || wasSpeed) native(Fact::GameSpeed, clamp(speed, 0.05f, 1)), wasSpeed = speed < 0.995f;
    if (n.ms > clockAgain) {
        clockAgain = n.ms + 700; // the game puts its own back
        const bool wants = stopClock || timeSpeed;
        if (wants || wasClock) native(Fact::ClockSpeed, stopClock ? 0x7fffffff : clockSpeeds[timeSpeed]), wasClock = wants;
    }
    if (n.ms < again) return;
    again = n.ms + 1500;
    if (blackout || wasBlackout) native(Fact::CityLightsOff, blackout != 0), wasBlackout = blackout;
    if (windSpeed || wasWind) native(Fact::Wind, windSpeed ? static_cast<float>(windSpeed) : -1.0f), wasWind = windSpeed;
    if (water || wasWater) native(Fact::WaterLevel, static_cast<float>(water)), wasWater = water;
}

bool stop() {
    if (wasClock) native(Fact::ClockSpeed, normalClock);
    if (wasBlackout) native(Fact::CityLightsOff, false);
    if (wasWind) native(Fact::Wind, -1.0f);
    if (wasWater) native(Fact::WaterLevel, 0.0f);
    if (wasSpeed) native(Fact::GameSpeed, 1.0f);
    if (wasWet) native(Fact::WetnessEnd), native(Fact::PuddlesEnd);
    if (wasWeather) native(Fact::WeatherFree);
    stopClock = timeSpeed = blackout = windSpeed = water = wet = weather = 0, gameSpeed = 100, slowUntil = 0;
    wasClock = wasBlackout = wasWind = wasWater = wasSpeed = wasWet = wasWeather = false;
    return true;
}

}

const Power worldPower = {"World", isOn, frame, stop};

void world::readClock(int& h, int& m) {
    h = m = 0;
    if (!known(Fact::Clock)) return;
    h = at<int32_t>(live(Fact::Clock)), m = at<int32_t>(live(Fact::Clock) + 4);
    if (h < 0 || h > 23 || m < 0 || m > 59) h = 12, m = 0;
}
void world::setClock(int h, int m) { native(Fact::ClockSet, h, m, 0, false); }
static uint64_t turnedAt;
void world::watchClock(const Now& n) {
    static uint64_t next;
    if (n.ms < next || n.ms - turnedAt < 1500) return;
    next = n.ms + 300;
    readClock(hour, minute);
}
void world::timeChanged() { turnedAt = nowMs(), setClock(hour, minute); }
uint32_t world::weatherKey() { return keys[weather]; }
void world::setWeather(uint32_t key) {
    int which = size(keys) - 1;
    while (which > 0 && keys[which] != key) which--;
    if (which != weather) weather = which, weatherChanged();
}
void world::weatherChanged() {
    if (weather == 0) return native(Fact::WeatherFree), void(wasWeather = false);
    native(Fact::WeatherSet, keys[weather], true, false, true, 3.0f, true, false);
    wasWeather = true;
}
void world::windChanged() { again = 0; }
void world::waterChanged() { again = 0; }
void world::wetChanged() {
    if (wet == 0) return native(Fact::WetnessEnd), native(Fact::PuddlesEnd), void(wasWet = false);
    native(Fact::Wetness, static_cast<float>(wet) / 100), native(Fact::Puddles, static_cast<float>(wet) / 100);
    wasWet = true;
}
void world::speedChanged() {}
void world::slow(float speed, uint32_t ms) { slowTo = speed, slowUntil = nowMs() + ms; }

void world::lightning() {
    const Now& n = powers::now();
    const Vec to = n.place + ahead(n.heading) * 26;
    float ground;
    native(Fact::Flash);
    native(Fact::Explode, Vec{to.x, to.y, surfaceBelow(to + Vec{0, 0, 30}, ground) ? ground : to.z}, 33, 0, 1.0f, true, false, 1.0f);
    say("Lightning", "there");
}

}
