// People through walls: a light frame around everybody near, also behind a house. And what is still dark on the map.
#include "aim.h"
#include "cars.h"
#include "cast.h"
#include "look.h"
#include "menu.h"
#include "parts.h"
#include "world.h"

namespace chancla {

int world::seesPeople, world::framesAhead = 1;
constexpr const char* const world::framesAheadNames[] = {"As it is", "One picture ahead", "Two pictures ahead"};

namespace {

using namespace world;

constinit Stick sticks[Sheet::mostSticks] = {};
int count;
float wideness, highness; // how wide the camera sees
bool isTold;

bool onScreen(const Vec& place, float& x, float& y) {
    alignas(16) static float out[8];
    out[0] = out[4] = -1;
    if (native<int>(Fact::ScreenPlace, place, &out[0], &out[4]) != 0) return false;
    x = out[0], y = out[4];
    return true;
}
// The game says where four places close to the middle are on the screen. How far apart they are gives the width.
bool measure(const Eye& e) {
    constexpr float far = 10, off = 0.5f;
    const Vec middle = e.place + e.ahead * far, right = e.ahead.cross(e.up) * off, up = e.up * off;
    float x1, x2, y1, y2, aside;
    if (!onScreen(middle - right, x1, aside) || !onScreen(middle + right, x2, aside) || !onScreen(middle - up, aside, y1) || !onScreen(middle + up, aside, y2)) return wideness > 0;
    const float wide = (x2 - x1) * far / (2 * off), high = (y1 - y2) * far / (2 * off);
    if (!(wide > 0.1f && wide < 50 && high > 0.1f && high < 50)) return wideness > 0;
    wideness = wide, highness = high;
    if (!isTold) {
        isTold = true;
        char room[90];
        Text t(room);
        t.tenths(wide * 100) << " and ";
        t.tenths(high * 100) << ", the middle off by ";
        t.tenths(size((x1 + x2) / 2 - 0.5f) * 1920) << " and ";
        t.tenths(size((y1 + y2) / 2 - 0.5f) * 1080);
        report("frames: how wide the camera sees: ", t.c_str());
    }
    return true;
}

void look(const Now& n) {
    constexpr float reach = 150, tall = 1.9f, half = 0.95f;
    count = 0;
    const Eye eye = eyeNow();
    if (!eye.isGood || !measure(eye)) {
        static bool isSaid;
        if (!isSaid) isSaid = true, report("frames: the camera cannot be read"), say("People through walls", "not in this version");
        return;
    }
    static Near near[size(sticks)];
    const int most_ = menu::isOpen() ? 10 : size(near); // the menu needs room on the sheet
    const float edge = 0.5f / wideness + 0.4f; // those a little beside the screen too: the camera may be on its way to them
    const Vec right = eye.ahead.cross(eye.up);
    const int found = nearest(Kind::Person, n.place, reach, near, most_, [&](Thing t) {
        const Vec way = t.place() - eye.place;
        const float far = way.dot(eye.ahead);
        return t != n.body && t.isOut() && far > 1.5f && size(way.dot(right)) < far * edge;
    });
    for (int i = 0; i < found; i++) {
        const Handle h = handleOf(near[i].thing, false);
        if (h && native<bool>(Fact::IsDead, h, true)) continue;
        const uint32_t rgb = h && (cast::isOurs(h) || cars::isEscort(h)) ? 0x5be08a : h && native<bool>(Fact::InCombat, h, n.player) ? 0xff4b4b : cast::isPolice(near[i].thing) ? 0x5aa2ff : 0xffffff;
        sticks[count++] = {near[i].place + Vec{0, 0, half}, near[i].place + Vec{0, 0, half - tall}, {rgb, 1 - 0.55f * near[i].distance / reach}};
    }
}

// ---- the map: one place after another, as if somebody had walked there
constexpr uint32_t ownMap = 0x36548962; // the game's number of it
constexpr float west = -10500, east = 3800, south = -8700, north = 9600, step = 25;
constexpr int across = static_cast<int>((east - west) / step) + 1, rows = static_cast<int>((north - south) / step) + 1, all = across * rows;
int at_ = -1; // not at work
void uncover() {
    if (at_ < 0) return;
    const uint64_t start = cycles();
    for (int i = 0; i < 400 && at_ < all && cycles() - start < link().cyclesPerMs * 2; i++, at_++)
        native(Fact::MapUncover, Vec{west + step * static_cast<float>(at_ % across), south + step * static_cast<float>(at_ / across), 0}, ownMap);
    showScore("Map", static_cast<float>(at_) * 100 / all, " %");
    if (at_ < all) return;
    native(Fact::MapRedraw, true, ownMap);
    at_ = -1;
    report("map: all of it was shown");
    say("Map", "all of it is there");
}

}

const Power sensePower = {"People through walls", [] { return seesPeople || count; }, [](const Now& n) { seesPeople && !n.inScene ? look(n) : void(count = 0); }, [] { return seesPeople = count = 0, true; }};
const Power mapPower = {"Map", [] { return at_ >= 0; }, [](const Now&) { uncover(); }, [] { return at_ = -1, true; }};

void world::uncoverMap() {
    if (at_ >= 0) return say("Map", "at work");
    at_ = 0;
}

void world::paintPeople(Sheet& sheet) {
    for (int i = 0; i < count; i++) sheet.stick[i] = sticks[i];
    sheet.sticks = count, sheet.across = wideness, sheet.upright = highness, sheet.picturesAhead = framesAhead;
}

}
