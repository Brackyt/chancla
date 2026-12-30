// The player's own way of driving for the autopilot: a number for everything that the game's driver can be told, some to start
// from, and three that can be kept.
#include "cars.h"
#include "menu.h"

namespace chancla {

constexpr const char* const cars::whoNames[] = {"The driver, along the route", "The getaway"};
constexpr const char* const cars::brakeNames[] = {"Off", "Late", "In time", "Early"};

namespace {

namespace tune = cars::tune;

// One bit of the style for each habit, in the order of the page. The rest of the style is what the game flees with.
constexpr int habitBit[tune::habits] = {0x1, 0x2, 0x80, 0x4, 0x8, 0x10, 0x20, 0x200, 0x80000, 0x40000, 0x200000};
constexpr int always = 0x40109000, getawayStyle = 0x199003;

constexpr int starts[][tune::count] = {
    // who, km/h, push, race, our brake, brakes, bends, backs up | stops: cars, people, lights | around: cars, parked, people, things | wrong side, lanes, shortcuts, small roads
    {0, 220, 100, 0, 1, 100, 100, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},     // as Reckless
    {1, 400, 100, 0, 0, 100, 100, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},     // the order of the other one of the two, and nothing of ours
    {0, 300, 100, 100, 1, 130, 150, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1},   // faster through bends
    {0, 220, 100, 0, 1, 100, 100, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1},     // around everything
};
constexpr int styleOf(const int* v) {
    int style = always;
    for (int i = 0; i < tune::habits; i++) if (v[tune::firstHabit + i]) style |= habitBit[i];
    return style;
}
static_assert(styleOf(starts[0]) == 0x40389204 && tune::count <= SavedTuning::most);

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
cars::Manner cars::tuned() {
    const int* v = saved().tuning.value;
    const auto part = [&](int which) { return static_cast<float>(v[which]) / 100; };
    const bool flees = !hasHabits();
    return {flees ? getaway : 0, static_cast<float>(v[tune::fastest]) / 3.6f, flees ? getawayStyle : styleOf(v), part(tune::push), part(tune::race), part(tune::brakes), part(tune::bends), v[tune::brake], v[tune::backsUp] != 0};
}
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
