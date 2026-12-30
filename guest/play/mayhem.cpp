// Chaos mode: every few seconds something else happens, and nobody knows what. It only takes what is switched off, and
// switches it off again, so it never undoes what the player chose.
#include "cars.h"
#include "menu.h"
#include "player.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int world::mayhem, world::mayhemPace = 1;
constexpr const char* const world::mayhemPaces[] = {"Every 10 seconds", "Every 20 seconds", "Every 40 seconds"};

namespace {

using namespace world;

template <Fact... f> constexpr bool (*with)() = [] { return have<f...>(); };
bool drives() { return powers::now().isDriving; }
bool walks() { return !powers::now().car; }

struct Happening {
    const char* name;
    int* number;       // that is set, and put back afterwards. nullptr: `once` does it all
    int usual, to;
    int seconds;
    void (*once)();    // at the beginning
    bool (*fits)();
    void (*after)() = nullptr; // when the number was put back
};

void hop() {
    const Now& n = powers::now();
    setVelocity(n.mover(), n.velocity + Vec{0, 0, 11});
}
void push() {
    const Now& n = powers::now();
    setVelocity(n.mover(), n.velocity + ahead(n.heading) * 35);
}
void spinAround() {
    const Now& n = powers::now();
    turn(n.car, {0, 0, n.heading + pi}, n.velocity * -1.0f);
}
void anyWeather() { weather = 1 + static_cast<int>(chance() * (size(weatherNames) - 1.01f)), weatherChanged(); }
void anyHour() { setClock(static_cast<int>(chance() * 23.99f), 0); }

constexpr Happening all[] = {
    {"Slow motion", &gameSpeed, 100, 35, 8, nullptr, with<Fact::GameSpeed>},
    {"No gravity", &floating, 0, 1, 10, nullptr, with<Fact::SetVelocity, Fact::HeightAbove>},
    {"Black hole", &hole, 0, 1, 9, nullptr, with<Fact::SetVelocity, Fact::SetSpin>},
    {"Raining bicycles", &carRain, 0, 1, 12, nullptr, with<Fact::CarMake, Fact::ModelAsk>},
    {"Raining animals", &animalRain, 0, 1, 12, nullptr, with<Fact::PersonMake, Fact::OutfitFind, Fact::ModelAsk>},
    {"Money rain", &moneyRain, 0, 1, 12, nullptr, with<Fact::FxAt>},
    {"Fireworks", &fireworks, 0, 1, 10, nullptr, with<Fact::Explode>},
    {"Meteor cars", &toys::meteors, 0, 1, 11, nullptr, with<Fact::CarMake, Fact::Burn, Fact::Explode>},
    {"Tornado", &toys::tornado, 0, 1, 15, nullptr, with<Fact::SetVelocity>},
    {"Earthquake", &quake, 0, 2, 10, nullptr, with<Fact::SetVelocity, Fact::CamShake>},
    {"Riot", &riot, 0, 1, 15, nullptr, with<Fact::Attack, Fact::CalmPerson, Fact::TasksStop>},
    {"Everybody runs", &panic, 0, 1, 12, nullptr, with<Fact::Flee>},
    {"Blackout", &blackout, 0, 1, 14, nullptr, with<Fact::CityLightsOff>},
    {"Party lights", &party, 0, 1, 12, nullptr, with<Fact::LightNow>},
    {"Drunk", &player::drunk, 0, 1, 12, nullptr, with<Fact::Drunk>},
    {"You are a giant", &toys::sizeMe, toys::usualSize, 250, 14, nullptr, nullptr},
    {"You are tiny", &toys::sizeMe, toys::usualSize, 40, 14, nullptr, nullptr},
    {"Everybody is a giant", &toys::sizePeople, toys::usualSize, 200, 14, nullptr, nullptr},
    {"Tiny traffic", &toys::sizeCars, toys::usualSize, 40, 14, nullptr, nullptr},
    {"Cars near me fly up", &launchPad, 0, 1, 12, nullptr, with<Fact::SetVelocity>},
    {"Rainbow", &cars::rainbow, 0, 1, 12, nullptr, drives},
    {"Slippery", &cars::drift, 0, 1, 10, nullptr, drives},
    {"Moon jumps", &player::jump, 0, 20, 14, nullptr, walks},
    {"Three stars", nullptr, 0, 0, 0, [] { player::stars = 3, player::starsChanged(); }, [] { return !player::neverWanted && player::stars < 3 && known(Fact::WantedSet); }},
    {"Launch all cars", nullptr, 0, 0, 0, launchAll, with<Fact::SetVelocity>},
    {"Lightning", nullptr, 0, 0, 0, lightning, with<Fact::Explode>},
    {"Hop", nullptr, 0, 0, 0, hop, drives},
    {"Full speed", nullptr, 0, 0, 0, push, drives},
    {"The other way", nullptr, 0, 0, 0, spinAround, drives},
    {"Another weather", nullptr, 0, 0, 0, anyWeather, [] { return known(Fact::WeatherSet) && !hurricane && !toys::tornado; }},
    {"Another time of day", nullptr, 0, 0, 0, anyHour, with<Fact::ClockSet>},
};
constexpr int paces[] = {10000, 20000, 40000};

struct Running { int which; uint64_t until; };
constinit Running running[3] = {};
int count, last = -1;
uint64_t nextAt;

void finish(int i) {
    const Happening& h = all[running[i].which];
    if (*h.number == h.to) *h.number = h.usual; // unless the player changed it meanwhile
    if (h.after) h.after();
    running[i] = running[--count];
}

bool isFree(const Happening& h) {
    if (h.fits && !h.fits()) return false;
    if (!h.number) return true;
    if (*h.number != h.usual || count == size(running)) return false;
    return !(h.number == &riot && zombies);
}

void begin(const Now& n) {
    int which = 0;
    for (int tries = 0; tries < 40; tries++) {
        which = static_cast<int>(chance() * (size(all) - 0.01f));
        if (which != last && isFree(all[which])) break;
        if (tries == 39) return;
    }
    const Happening& h = all[last = which];
    report("chaos mode: ", h.name);
    if (h.number) *h.number = h.to, running[count++] = {which, n.ms + static_cast<uint64_t>(h.seconds) * 1000};
    if (h.once) h.once();
    say("Chaos", h.name);
}

void frame(const Now& n) {
    if (!mayhem) {
        while (count) finish(count - 1);
        nextAt = 0;
        return;
    }
    for (int i = 0; i < count; i++)
        if (n.ms >= running[i].until) finish(i--);
    if (n.isDead || n.inScene) return void(nextAt = n.ms + 4000);
    if (!nextAt) nextAt = n.ms + 4000;
    if (n.ms >= nextAt) nextAt = n.ms + static_cast<uint64_t>(paces[mayhemPace]), begin(n);
    showScore("Next chaos", static_cast<float>(nextAt - n.ms) / 1000, " s");
}

}

const Power mayhemPower = {"Chaos mode", [] { return mayhem || count; }, frame, [] {
                               mayhem = 0;
                               while (count) finish(count - 1);
                               nextAt = 0;
                               return true;
                           }};

}
