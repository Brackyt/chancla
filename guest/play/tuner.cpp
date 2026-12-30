// The player's own way of driving for the autopilot: a number for everything that the game's driver can be told, some to start
// from, and three that can be kept.
#include "cars.h"
#include "menu.h"

namespace chancla {

constexpr const char* const cars::whoNames[] = {"The usual driver", "The getaway"};
constexpr const char* const cars::brakeNames[] = {"Off", "Late", "In time", "Early"};

namespace {

namespace tune = cars::tune;

// One bit of the style for each habit, in the order of the page. The rest of the style is what the game flees with.
constexpr int habitBit[tune::habits] = {0x1, 0x2, 0x80, 0x4, 0x8, 0x10, 0x20, 0x200, 0x80000, 0x40000, 0x200000};
constexpr int always = 0x40109000;

constexpr int starts[][tune::count] = {
    // who, km/h, push, race, our brake, brakes, bends, backs up | stops: cars, people, lights | around: cars, parked, people, things | wrong side, lanes, shortcuts, small roads
    {1, 400, 100, 100, 0, 130, 100, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},   // Reckless: the order of the other one of the two, racing, and later on the brakes
    {1, 400, 100, 100, 0, 130, 150, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},   // the same, faster through bends
    {0, 220, 100, 0, 1, 100, 100, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},     // the usual driver, in a hurry
    {0, 220, 100, 0, 1, 100, 100, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1},     // around everything
};
constexpr int styleOf(const int* v) {
    int style = always;
    for (int i = 0; i < tune::habits; i++) if (v[tune::firstHabit + i]) style |= habitBit[i];
    return style;
}
static_assert(styleOf(starts[2]) == 0x40389204 && tune::count <= SavedTuning::most);

cars::Manner mannerOf(const int* v) {
    const auto part = [&](int which) { return static_cast<float>(v[which]) / 100; };
    const bool flees = v[tune::who] != 0;
    return {flees ? cars::getaway : 0, static_cast<float>(v[tune::fastest]) / 3.6f, flees ? cars::getawayStyle : styleOf(v), part(tune::push), part(tune::race), part(tune::brakes), part(tune::bends), v[tune::brake], v[tune::backsUp] != 0};
}

void take(const int* from) {
    SavedTuning& t = saved().tuning;
    t.isUsed = 1;
    for (int i = 0; i < tune::count; i++) t.value[i] = from[i];
}

}

void cars::setUpTuning() {
    if (saved().tuning.isUsed) return;
    const Saving saving;
    take(starts[0]);
}
cars::Manner cars::tuned() { return mannerOf(saved().tuning.value); }
cars::Manner cars::recklessly() { return mannerOf(starts[0]); }
bool cars::hasHabits() { return !saved().tuning.value[tune::who]; }
void cars::startTuning(int which) {
    take(starts[which]), tuningChanged();
    say("Mine", "starts from there");
}
void cars::useTuning(int slot) {
    const SavedTuning& t = saved().keptTuning[slot];
    if (!t.isUsed) return keepTuning(slot);
    take(t.value), tuningChanged();
    say("Mine", "drives like that now");
}
void cars::keepTuning(int slot) {
    const Saving saving;
    saved().keptTuning[slot] = saved().tuning;
    say("Mine", "is kept");
}
void cars::tellTuning(int slot, Text& out) {
    const SavedTuning& t = saved().keptTuning[slot];
    if (!t.isUsed) return void(out << "free");
    out << t.value[tune::fastest] << " km/h, " << t.value[tune::bends] << " %";
}

}
