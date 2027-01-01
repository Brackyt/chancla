// The speedometer: a round one at the lower right, while you sit in something and the menu is closed.
#include "cars.h"
#include "look.h"
#include "parts.h"
#include "powers.h"

namespace chancla {

int cars::speedometer;
constexpr const char* const cars::speedometerNames[] = {"Off", "km/h", "mph"};

void cars::paintSpeed(Sheet& sheet, float seconds) {
    static float shown, open, fullNow = 200;
    const Now& n = powers::now();
    const bool isThere = speedometer && n.car && !n.isDead && !n.inScene && !menu::isOpen();
    open = clamp(open + (isThere ? 6 : -6) * seconds, 0, 1);
    if (open <= 0) return void(shown = 0);
    const bool isMiles = speedometer == 2;
    const float speed = n.car ? n.velocity.size() * (isMiles ? 2.23694f : 3.6f) : 0;
    shown = mix(shown, speed, clamp(14 * seconds, 0, 1));
    // The scale grows with what the vehicle can do, and stays for this ride.
    const float want = speed > 290 ? 600.0f : speed > 190 ? 300.0f : isMiles ? 160.0f : 200.0f;
    static Handle car;
    if (!(car == n.car)) car = n.car, fullNow = want;
    fullNow = mix(fullNow, most(fullNow, want), clamp(4 * seconds, 0, 1));

    constexpr float x = 1712, y = 872, radius = 122, from = -0.36f, whole = 0.72f;
    const float a = ease(open), part = clamp(shown / fullNow, 0, 1);
    const Theme& t = theme();
    sheet.useLayer(0);
    sheet.dot(x, y, radius + 12, {0x0c0c12, 0.55f * a});
    sheet.arc(x, y, radius, 12, from, from + whole, {0xffffff, 0.16f * a});
    if (part > 0.01f) sheet.arc(x, y, radius, 12, from, from + whole * part, {part > 0.85f ? 0xff4b4b : t.to, a});
    char number[12];
    Text(number) << static_cast<int>(shown + 0.5f);
    sheet.words(number, x - radius, y - 50, 2 * radius, 74, {0xffffff, a}, Side::Middle, Font::Heavy);
    sheet.words(speedometerNames[isMiles ? 2 : 1], x - radius, y + 44, 2 * radius, 26, {0xb9b7c6, a}, Side::Middle);
}

}
