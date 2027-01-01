#include "eye.h"

#include "native.h"
#include "parts.h"

namespace chancla {

// Ahead, up, and the place: its east and north count from the middle of a square of 32 m, whose number comes behind them.
Eye eyeNow() {
    if (!known(Fact::CameraAhead)) return {};
    const uint64_t from = live(Fact::CameraAhead);
    const auto three = [&](uint32_t place) { return Vec{at<float>(from + place), at<float>(from + place + 4), at<float>(from + place + 8)}; };
    constexpr float square = 32;
    Eye e = {three(0x20), three(0), three(0x10)};
    e.place += Vec{square * at<int16_t>(from + 0x2c), square * at<int16_t>(from + 0x2e), 0};
    const auto isOne = [](const Vec& v) { return size(v.dot(v) - 1) < 0.02f; };
    e.isGood = isOne(e.ahead) && isOne(e.up) && size(e.ahead.dot(e.up)) < 0.02f && e.place.isSane();
    return e;
}

bool see(const Eye& eye, float across, float upright, const Vec& place, float& x, float& y) {
    const Vec way = place - eye.place;
    const float far = way.dot(eye.ahead);
    if (far < 0.5f) return false;
    x = (0.5f + across * way.dot(eye.ahead.cross(eye.up)) / far) * 1920, y = (0.5f - upright * way.dot(eye.up) / far) * 1080;
    return true;
}

Eye eyeAhead(int pictures) {
    static Eye now, step;
    static uint64_t changed;
    const Eye e = eyeNow();
    if (!e.isGood) return now = {}, e;
    const uint64_t turn = peek(link().frames); // one for each picture of the game
    const Vec moved = e.place - now.place, turned = e.ahead - now.ahead, tilted = e.up - now.up;
    if (moved.size() + turned.size() + tilted.size() > 0.000001f) {
        // A cut to somewhere else is no movement, and neither is a first look.
        const bool goesOn = now.isGood && turn - changed <= 2 && moved.size() < 5 && turned.size() < 0.5f && tilted.size() < 0.5f;
        step = goesOn ? Eye{moved, turned, tilted, true} : Eye{};
        now = e, changed = turn;
    } else if (turn - changed > 1) {
        step = {};
    }
    if (!step.isGood || pictures <= 0) return e;
    const auto by = static_cast<float>(pictures);
    Eye next = {e.place + step.place * by, (e.ahead + step.ahead * by).unit(), {}, true};
    const Vec up = e.up + step.up * by;
    next.up = (up - next.ahead * up.dot(next.ahead)).unit();
    return next;
}

int drawStick(const Sheet& sheet, const Stick& s, const Eye& eye, Figure* out) {
    float x, top, x2, bottom;
    if (!see(eye, sheet.across, sheet.upright, s.top, x, top) || !see(eye, sheet.across, sheet.upright, s.bottom, x2, bottom)) return 0;
    const float middle = (x + x2) / 2, high = most(bottom - top, 7.0f), wide = high * 0.46f;
    if (high > 1000 || middle < 10 || middle > 1910 || top < 5 || top > 1075) return 0;
    out[0] = {Shape::Box, false, middle - wide / 2, top, wide, high, least(8.0f, wide / 3), 0, s.color.fade(0.22f), {}};
    out[1] = {Shape::Box, false, middle - wide / 2, top - 5, wide, 3, 1, 0, s.color, {}};
    return 2;
}

}
