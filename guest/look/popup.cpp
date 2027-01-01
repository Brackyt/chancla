// That there is a newer version: a card in the upper middle of the screen, the same in all three looks.
#include "look.h"

namespace chancla {

void paintPopup(const PopupScene& p, Sheet& sheet) {
    constexpr uint32_t white = 0xffffff, dark = 0x0c0c12, dusk = 0x23202f, grey = 0xb9b7c6;
    constexpr float lean = 0.17f, w = 800, x = 960 - w / 2, in = 52;
    const Theme& t = theme();
    const float a = ease(p.open), y = 236 - 26 * (1 - a);
    const bool isFailed = p.kind == PopupKind::Failed;
    char loud[96];
    const auto inCapitals = [&](const char* text) { return shout(loud, text), static_cast<const char*>(loud); };
    sheet.useLayer(1);
    sheet.slab(x, y, w, 76, lean, {t.from, a}, {t.to, a}, 15);
    sheet.icon(Icon::Slipper, x + 36, y + 15, 46, {t.ink, a});
    sheet.fit(inCapitals(isFailed ? "The update did not work" : "New version of Chancla"), x + 100, y + 18, w - 160, 38, {t.ink, a}, Side::Left, Font::Heavy);

    const float top = y + 84;
    sheet.slab(x, top, w, 282, 0.05f, {dark, 0.93f * a}, {dusk, 0.93f * a}, 15);
    if (isFailed) {
        char text[132];
        Text(text) << p.code << ": " << tr(p.why);
        sheet.lines(text, x + in, top + 44, w - 2 * in, 27, {white, a});
    } else {
        constexpr float each = 300, tall = 100;
        const auto version = [&](float left, const char* what, const char* number, bool isNew) {
            isNew ? sheet.slab(left, top + 26, each, tall, lean, {t.from, a}, {t.to, a}, 12) : sheet.slab(left, top + 26, each, tall, lean, {white, 0.1f * a}, 12);
            sheet.fit(inCapitals(what), left + 24, top + 36, each - 48, 20, {isNew ? t.ink : grey, a}, Side::Middle);
            sheet.fit(number, left + 24, top + 62, each - 48, 44, {isNew ? t.ink : white, a}, Side::Middle, Font::Heavy);
        };
        version(x + in, "Your version", p.ours, false);
        version(x + w - in - each, "New version", p.newer, true);
        sheet.icon(Icon::Right, 960 - 21, top + 55, 42, {t.to, a});
        sheet.fit(p.where, x + in, top + 144, w - 2 * in, 22, {grey, a}, Side::Middle);
    }

    const float foot = top + 190;
    if (p.kind == PopupKind::Ask || isFailed) {
        // The button fills while it is held.
        constexpr float yes = 392, no = 288, tall = 58;
        const float left = x + in, right = x + w - in - no;
        sheet.slab(left, foot, yes, tall, lean, {white, 0.14f * a}, 10);
        if (p.hold > 0.06f) sheet.slab(left, foot, yes * p.hold, tall, lean, {t.from, a}, {t.to, a}, 0);
        sheet.icon(Icon::Right, left + 30, foot + 16, 26, {p.hold > 0.1f ? white : t.to, a});
        sheet.fit(inCapitals(isFailed ? "Hold D-pad Right: try again" : "Hold D-pad Right: update"), left + 62, foot + 16, yes - 82, 25, {white, a});
        sheet.slab(right, foot, no, tall, lean, {white, 0.14f * a}, 10);
        sheet.icon(Icon::Left, right + 30, foot + 16, 26, {t.to, a});
        sheet.fit(inCapitals(isFailed ? "D-pad Left: close" : "D-pad Left: later"), right + 62, foot + 16, no - 82, 25, {white, a});
        return;
    }
    const bool isStarting = p.kind == PopupKind::Starting;
    const float wide = w - 2 * in;
    sheet.box(x + in, foot, wide, 12, {white, 0.16f * a}, 6);
    sheet.box(x + in, foot, most(12.0f, wide * (isStarting ? 1 : p.part)), 12, {t.to, a}, 6);
    sheet.fit(isStarting ? "It starts. Stay in the game" : "Loading. Stay in the game", x + in, foot + 26, wide, 24, {white, a});
}

}
