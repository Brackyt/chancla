// People through walls: a light frame around everybody near, also behind a house. And what is still dark on the map.
#include "aim.h"
#include "cars.h"
#include "cast.h"
#include "look.h"
#include "menu.h"
#include "parts.h"
#include "world.h"

namespace chancla {

int world::seesPeople;

namespace {

using namespace world;

struct Frame { float x, y, w, h; uint32_t rgb; float alpha; };
constinit Frame frames[24] = {};
int count;

// Where a place is on the screen, in the sheet's own numbers. false: beside it.
bool onScreen(const Vec& place, float& x, float& y) {
    alignas(16) static float out[8];
    out[0] = out[4] = -1;
    if (native<int>(Fact::ScreenPlace, place, &out[0], &out[4]) != 0) return false;
    x = out[0] * 1920, y = out[4] * 1080;
    return out[0] > 0.005f && out[0] < 0.995f && out[4] > 0.005f && out[4] < 0.995f;
}

void look(const Now& n) {
    constexpr float reach = 150, tall = 1.9f;
    count = 0;
    const Look l = lookNow(n);
    static Near near[size(frames)];
    const int most_ = menu::isOpen() ? 10 : size(near); // the menu needs room on the sheet
    const int found = nearest(Kind::Person, n.place, reach, near, most_, [&](Thing t) { return t != n.body && t.isOut() && (t.place() - l.eye).dot(l.ahead) > 1.5f; });
    for (int i = 0; i < found; i++) {
        const Handle h = handleOf(near[i].thing, false);
        if (h && native<bool>(Fact::IsDead, h, true)) continue;
        float x, top, bottom, x2;
        if (!onScreen(near[i].place + Vec{0, 0, 0.95f}, x, top) || !onScreen(near[i].place + Vec{0, 0, 0.95f - tall}, x2, bottom)) continue;
        const float high = most(bottom - top, 7.0f), wide = high * 0.46f;
        if (high > 1000) continue;
        const uint32_t rgb = h && (cast::isOurs(h) || cars::isEscort(h)) ? 0x5be08a : h && native<bool>(Fact::InCombat, h, n.player) ? 0xff4b4b : cast::isPolice(near[i].thing) ? 0x5aa2ff : 0xffffff;
        frames[count++] = {(x + x2) / 2 - wide / 2, top, wide, high, rgb, 1 - 0.55f * near[i].distance / reach};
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
    sheet.useLayer(0);
    for (int i = 0; i < count; i++) {
        const Frame& f = frames[i];
        sheet.box(f.x, f.y, f.w, f.h, {f.rgb, 0.22f * f.alpha}, least(8.0f, f.w / 3));
        sheet.box(f.x, f.y - 5, f.w, 3, {f.rgb, f.alpha}, 1);
    }
}

}
