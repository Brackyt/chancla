// The other look: a panel at the side with rows below each other, as menus used to be.
#include "look.h"
#include "pictures.h"

namespace chancla {

namespace {

constexpr uint32_t white = 0xffffff, dark = 0x100f18, ink = 0x12121a, grey = 0xa9a7b8, paper = 0xf3f2f7, night = 0x1b1a26, pale = 0xc3c2cd, dim = 0x55535f;
constexpr float w = 470, head = 118, bar = 38, line = 45, footOfOne = 44, in = 24, top = 86;
constexpr int most_ = 11;

constexpr Theme themes[] = {{0xff5a3c, 0xffb545, 0x24070a}, {0xc6f51a, 0xf2ff5e, 0x141a00}, {0x24d3c5, 0x6bf7e4, 0x02201e}, {0xff3d9a, 0xff8ad1, 0x2a0016}, {0x7a5cff, 0x4fc3ff, 0x080322}};

void valueOf(Sheet& sheet, const Seen& r, float right, float y, bool isChosen, const Scene& s, float a) {
    const Theme& t = theme();
    const uint32_t text = isChosen ? ink : white;
    if (r.kind == RowKind::Switch) {
        const float x = right - 24, box = y + 11;
        sheet.box(x, box, 23, 23, {r.isOn ? t.from : isChosen ? 0x8c8b98u : 0x6d6b7cu, a}, 5);
        if (r.isOn) sheet.icon(Icon::Star, x + 3, box + 3, 17, {t.ink, a});
        else sheet.box(x + 3, box + 3, 17, 17, {isChosen ? paper : night, a}, 3);
    } else if (r.kind == RowKind::Dial) {
        const float x = right - 190, wide = 110;
        sheet.box(x, y + 21, wide, 4, {isChosen ? pale : dim, a}, 2);
        sheet.box(x, y + 21, wide * r.part, 4, {isChosen ? ink : t.from, a}, 2);
        sheet.dot(x + wide * r.part, y + 23, s.isEditing && isChosen ? 10 : 7, {isChosen ? ink : white, a});
        sheet.fit(r.value, right - 74, y + 10, 74, 22, {text, a}, Side::Right);
    } else if (r.kind == RowKind::Folder || r.kind == RowKind::Browse) {
        sheet.icon(Icon::Right, right - 13, y + 16, 13, {isChosen ? ink : grey, 0.8f * a});
        sheet.fit(r.value, right - 120, y + 11, 98, 20, {isChosen ? ink : grey, a}, Side::Right);
    } else if (r.isList) {
        sheet.fit(r.value, right - 170, y + 12, 170, 19, {isChosen ? ink : grey, 0.9f * a}, Side::Right);
    } else if (r.value[0]) {
        const bool isOpen = isChosen && (s.isEditing || (s.isUsual && (r.kind == RowKind::Pick || r.kind == RowKind::Spin)));
        if (isOpen) sheet.icon(Icon::Right, right - 14, y + 16, 14, {ink, a});
        sheet.fit(r.value, right - 200, y + 10, isOpen ? 178 : 200, 21, {isChosen ? ink : t.to, a}, Side::Right);
        if (isOpen) sheet.icon(Icon::Left, right - 212 + clamp(178 - widthOf(r.value, 21), 0, 170), y + 16, 14, {ink, a});
    }
}

}

const Theme& theme() {
    const int n = option::of(option::accent);
    return themes[n >= 0 && n < size(themes) ? n : 0];
}

void paintClassic(const Scene& s, Sheet& sheet) {
    const Theme& t = theme();
    const float a = s.open;
    if (a > 0) {
        const bool isLeft = option::of(option::side) == 0;
        const float x = (isLeft ? 96 : 1920 - 96 - w) + (isLeft ? -40 : 40) * (1 - ease(a)), rows = static_cast<float>(least(most(s.count, 1), most_));
        const float first = clamp(s.glide - static_cast<float>(most_ / 2), 0, static_cast<float>(most(0, s.count - most_)));
        const float list = top + head + bar, height = line * rows;
        Seen shown;
        if (s.count) see(s.here(), s.here().cursor, shown);
        if (s.onBar) Text(shown.hint) << tr(barHint);
        const float foot = footOfOne + (linesOf(shown.hint, w - 2 * in, 18) > 1 ? 22 : 0);
        sheet.boxBlend(x, top, w, head, {t.from, a}, {t.to, a}, 9);
        sheet.slab(x + w * 0.52f, top, 60, head, 0.5f, {white, 0.13f * a});
        sheet.slab(x + w * 0.70f, top, 26, head, 0.5f, {white, 0.13f * a});
        sheet.box(x, top + head - 9, w, bar + height + foot + 9, {dark, 0.88f * a});
        sheet.fit(titleOf(s.here()), x + in, top + 18, w - 130, 58, {t.ink, a * ease(s.turn)}, Side::Left, Font::Script);
        sheet.icon(Icon::Slipper, x + w - 66, top + 20, 42, {t.ink, a});
        char text[32];
        Text(text) << s.here().cursor + (s.count > 0) << " / " << s.count;
        sheet.words(text, x + in, top + head - 36, w - 2 * in, 20, {t.ink, 0.85f * a}, Side::Right);
        if (s.depth > 1) sheet.fit(titleOf(s.path[s.depth - 1]), x + in, top + head - 34, w - 160, 17, {t.ink, 0.65f * a});
        // The search bar: up from the first row.
        if (s.onBar) sheet.box(x, top + head, w, bar, {blend(0xf6f5fa, t.to, s.punch), a}), sheet.box(x, top + head, 6, bar, {t.from, a});
        else sheet.box(x + 12, top + head + 5, w - 24, bar - 8, {white, 0.09f * a}, 6);
        sheet.icon(Icon::Search, x + in, top + head + 11, 17, {s.onBar ? ink : t.to, a});
        sheet.words(barText, x + in + 28, top + head + 8, w - 100, 20, {s.onBar ? ink : grey, a});
        if (s.count && !s.onBar) {
            const float y = list + (s.glide - first) * line;
            sheet.box(x, clamp(y, list, list + height - line), w, line, {blend(0xf6f5fa, t.to, s.punch), a});
            sheet.box(x, clamp(y, list, list + height - line), 6, line, {t.from, a});
        } else if (!s.count) {
            sheet.words("Nothing here yet", x + in, list + 10, w, 22, {grey, a});
        }
        for (int i = static_cast<int>(first); i < s.count && static_cast<float>(i) < first + rows; i++) {
            const float y = list + (static_cast<float>(i) - first) * line;
            if (y < list - 4 || y > list + height - line + 4) continue;
            Seen r;
            see(s.here(), i, r);
            const bool isChosen = i == s.here().cursor && !s.onBar;
            const float strong = a * (r.isReady ? 1 : 0.4f), shift = 26 * (1 - ease(s.turn)) * static_cast<float>(s.direction);
            const float room = r.kind == RowKind::Line ? w - 2 * in : r.kind == RowKind::Dial ? 210 : r.isList || r.kind == RowKind::Pick || r.kind == RowKind::Spin ? 226 : r.value[0] ? 300 : 380;
            if (r.isStarred) sheet.icon(Icon::Star, x + 9, y + 15, 13, {t.from, strong});
            sheet.fit(r.name, x + in + shift, y + 9, room, 24, {isChosen ? ink : white, strong * ease(s.turn)});
            valueOf(sheet, r, x + w - in, y, isChosen, s, strong);
            if (isChosen && r.isList && r.picture) {
                const float px = isLeft ? x + w + 176 : x - 176, py = clamp(y + line / 2, list + 60, list + height);
                if (pictures::isReady(r.picture)) sheet.box(px - 162, py - 84, 324, 168, {dark, 0.8f * a}, 9);
                pictures::show(r.picture, px, py, r.isSquare ? 152 : 304, 152, a);
            }
            if (isChosen && s.hold > 0) sheet.box(x, y + line - 4, w * s.hold, 4, {t.from, a});
        }
        if (s.count > most_) {
            const float part = rows / static_cast<float>(s.count);
            sheet.box(x + w - 5, list + first / static_cast<float>(s.count) * height, 3, most(18.0f, height * part), {white, 0.5f * a}, 1.5f);
        }
        Seen r;
        if (s.count) {
            see(s.here(), s.here().cursor, r);
            sheet.lines(s.isTyping ? "Type a part of the name" : s.onBar ? barHint : r.hint, x + in, list + height + 12, w - 2 * in, 18, {grey, a});
        }
        // What the buttons do.
        sheet.box(x, list + height + foot, w, 34, {dark, 0.88f * a});
        float at = x + in;
        const auto tell = [&](Icon icon, const char* what) {
            sheet.icon(icon, at, list + height + foot + 8, 16, {t.to, a});
            sheet.words(what, at + 22, list + height + foot + 6, 120, 17, {white, 0.8f * a});
            at += 36 + widthOf(what, 17);
        };
        if (s.onBar) r = {};
        const bool canChange = r.kind == RowKind::Dial || r.kind == RowKind::Pick || r.kind == RowKind::Spin;
        tell(s.isUsual ? Icon::Cross : Icon::Right, r.isList ? "Use" : "Select");
        tell(s.isUsual ? Icon::Circle : Icon::Left, s.depth ? "Back" : "Close");
        if (canChange && (s.isUsual || s.isEditing)) tell(Icon::LeftRight, "Change");
        if (s.isUsual && s.here().catalog && s.count > 10) tell(Icon::LeftRight, "Jump 10");
        if (r.canBeQuick) tell(Icon::Bolt, "Hold: quick button");
        if (r.isList) tell(Icon::Star, "Hold: favourite");
    }
    if (s.said) {
        const float comes = ease(s.saidAge * 7), fade = comes * clamp((s.saidFor - s.saidAge) * 5, 0, 1);
        const float w1 = widthOf(s.said, 25), w2 = widthOf(s.saidValue, 25), left = 960 - (w1 + w2 + 14) / 2;
        sheet.useLayer(1);
        sheet.box(left - 28, 966, w1 + w2 + 70, 48, {dark, 0.82f * fade}, 24);
        sheet.words(s.said, left, 977, w1 + 20, 25, {white, fade});
        sheet.words(s.saidValue, left + w1 + 14, 977, w2 + 30, 25, {t.to, fade});
    }
}

}
