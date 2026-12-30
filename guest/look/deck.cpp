// The main look: cards at the lower edge of the screen, leaning forward, with the road above them left free.
#include "look.h"
#include "pictures.h"

namespace chancla {

namespace {

constexpr uint32_t white = 0xffffff, dark = 0x0c0c12, dusk = 0x23202f, grey = 0xb9b7c6;
constexpr float lean = 0.17f, pitch = 226, cardW = 212, cardH = 146, bigW = 306, bigH = 196, floorY = 954, tabY = 976, tabH = 42;

struct Card {
    float x, y, w, h; // x: the middle
    float focus, alpha, lean;
    float left() const { return x - w / 2; }
};

template <uint32_t n> void shout(char (&out)[n], const char* text) {
    Text t(out);
    bool isAccent = false; // the small ones of these are 0x20 above the large ones
    for (text = tr(text); *text; text++) {
        const auto c = static_cast<uint8_t>(*text);
        t << (isAccent && c >= 0xa0 && c != 0xb7 && c != 0xbf ? static_cast<char>(c - 0x20) : upper(*text));
        isAccent = c == 0xc3;
    }
}

// Where the chosen card stands: with few cards the row is in the middle, with many it runs through below.
float middleOf(float glide, int count) {
    constexpr float around = 3;
    const auto last = static_cast<float>(count - 1);
    if (last <= 2 * around) return 960 + (glide - last / 2) * pitch;
    if (glide < around) return 960 - (around - glide) * pitch;
    if (glide > last - around) return 960 + (glide - (last - around)) * pitch;
    return 960;
}

void dialOn(Sheet& sheet, const Card& c, const Seen& r, const Scene& s) {
    const float radius = 50, y = c.y + 70;
    sheet.arc(c.x, y, radius, 9, -0.36f, 0.36f, {white, 0.18f * c.alpha});
    if (r.part > 0.01f) sheet.arc(c.x, y, radius, 9, -0.36f, -0.36f + 0.72f * r.part, {theme().to, c.alpha});
    const float knob = (-0.36f + 0.72f * r.part) * 2 * pi;
    sheet.dot(c.x + sine(knob) * (radius - 4.5f), y - cosine(knob) * (radius - 4.5f), s.isEditing ? 10 : 7, {white, c.alpha});
    sheet.fit(r.value, c.x - 42, y - 17, 84, 27, {white, c.alpha}, Side::Middle);
    if (!s.isUsual) return;
    const float bounce = 2 * sine(s.time * 6);
    sheet.icon(Icon::Up, c.x + radius + 22, y - 22 - bounce, 18, {white, c.alpha});
    sheet.icon(Icon::Down, c.x + radius + 22, y + 4 + bounce, 18, {white, c.alpha});
}

void card(Sheet& sheet, const Card& c, const Seen& r, const Scene& s, bool isChosen) {
    const Theme& t = theme();
    const float a = c.alpha * (r.isReady ? 1 : 0.5f), glow = isChosen ? s.punch : 0;
    const bool isLit = r.isOn;
    if (c.focus > 0.05f) {
        const float edge = 4 * c.focus;
        sheet.slab(c.left() - edge, c.y - edge, c.w + 2 * edge, c.h + 2 * edge, c.lean, {s.isEditing ? t.to : white, c.alpha * c.focus}, 18);
    }
    if (isLit) sheet.slab(c.left(), c.y, c.w, c.h, c.lean, {t.from, a}, {t.to, a}, 15);
    else sheet.slab(c.left(), c.y, c.w, c.h, c.lean, {dark, mix(0.74f, 0.95f, c.focus) * c.alpha}, {blend(dusk, t.from, 0.5f * c.focus), mix(0.62f, 0.95f, c.focus) * c.alpha}, 15);
    // What moves leaves stripes behind.
    const float fast = isChosen ? clamp(size(s.speed) / 9 - 0.15f, 0, 1) : 0;
    for (int i = 0; i < 4 && fast > 0.02f; i++) {
        const float long_ = (90 + 40 * static_cast<float>(i % 3)) * fast, y = c.y + 26 + 42 * static_cast<float>(i), side = s.speed > 0 ? -1 : 1;
        sheet.slab(c.x + side * (c.w / 2 + 8 + long_ / 2) - long_ / 2, y, long_, 7, c.lean, {t.to, 0.85f * fast * c.alpha});
    }
    if (glow > 0.01f) sheet.slab(c.left(), c.y, c.w, c.h, c.lean, {white, 0.75f * glow * c.alpha}, 15);

    const uint32_t ink = isLit ? t.ink : white, soft = isLit ? t.ink : grey;
    const float in = 20 + c.h * c.lean * 0.5f, x = c.left() + in, w = c.w - 2 * in + 10;
    char name[48];
    shout(name, r.name);
    if (r.isList) {
        // A picture is drawn by the game over everything, so it gets a place of its own above the name.
        const float pw = c.w - 56, ph = pw / 2, py = c.y + 8 + ph / 2;
        const bool hasPicture = r.picture && pictures::isReady(r.picture);
        if (r.picture && c.alpha > 0.3f) pictures::show(r.picture, c.x + 4, py, r.isSquare ? ph : pw, ph, a * s.open * (isChosen || c.focus > 0.4f ? 1 : 0.8f), size(static_cast<float>(c.x) - 960) < 900);
        if (!hasPicture) sheet.icon(r.icon, c.x - 22, c.y + c.h * 0.5f - 46, 44, {t.to, 0.8f * a});
        sheet.fit(name, c.left() + 16, c.y + c.h - mix(47, 58, c.focus), c.w - 34, mix(19, 27, c.focus), {ink, a}, Side::Middle);
        if (c.focus > 0.3f) sheet.fit(r.value, c.left() + 10, c.y + c.h - 27, c.w - 34, 16, {grey, a * c.focus}, Side::Middle);
        if (r.isStarred) sheet.icon(Icon::Star, c.left() + c.w - 32 + c.h * c.lean * 0.3f, c.y + 10, 20, {t.to, a});
        if (isChosen && s.hold > 0) sheet.arc(c.x, c.y - 34, 17, 6, 0, s.hold, {t.to, 1});
        return;
    }
    if (isChosen && s.hold > 0) sheet.arc(c.x, c.y - 34, 17, 6, 0, s.hold, {t.to, 1});
    const bool isDial = r.kind == RowKind::Dial && isChosen && c.focus > 0.5f;
    if (isDial) {
        dialOn(sheet, c, r, s);
        sheet.fit(name, c.left() + 14, c.y + c.h - 50, c.w - 34, 26, {white, a}, Side::Middle);
        return;
    }
    const float big = mix(34, 44, c.focus);
    sheet.icon(r.icon, x + 6, c.y + 18, big, {isLit ? t.ink : t.to, a});
    if (r.kind == RowKind::Folder || r.kind == RowKind::Browse) sheet.icon(s.isUsual ? Icon::Right : Icon::Up, x + w - 14, c.y + 22, 15, {soft, 0.55f * a});
    if (r.kind == RowKind::Dial) {
        sheet.slab(x - 8, c.y + c.h - 13, w, 4, lean, {white, 0.18f * a});
        sheet.slab(x - 8, c.y + c.h - 13, w * r.part, 4, lean, {t.to, a});
    }
    if (r.kind == RowKind::Line) return; // a whole sentence: it stands above the cards
    const bool hasValue = r.value[0] != 0;
    const bool canChange = r.kind == RowKind::Pick || r.kind == RowKind::Spin;
    sheet.fit(name, x - 6, c.y + c.h - (hasValue ? mix(62, 84, c.focus) : mix(42, 60, c.focus)), w, mix(22, 35, c.focus), {ink, a});
    if (!hasValue) return;
    const float vy = c.y + c.h - mix(36, 41, c.focus);
    const uint32_t tint = isLit ? t.ink : r.kind == RowKind::Switch ? grey : t.to;
    if (canChange && isChosen && s.isEditing) {
        const float bounce = 3 * sine(s.time * 7);
        sheet.icon(Icon::Left, x - 10 - bounce, vy + 3, 18, {white, a});
        sheet.icon(Icon::Right, x + w - 16 + bounce, vy + 3, 18, {white, a});
        sheet.fit(r.value, x + 10, vy, w - 28, 22, {t.to, a}, Side::Middle);
    } else {
        if (canChange && isChosen && s.isUsual) {
            const float bounce = 2 * sine(s.time * 6);
            sheet.icon(Icon::Up, x + w - 14, c.y + 20 - bounce, 18, {white, a});
            sheet.icon(Icon::Down, x + w - 14, c.y + 44 + bounce, 18, {white, a});
        }
        sheet.fit(r.value, x - 8, vy, w, mix(17, 21, c.focus), {tint, a * (r.kind == RowKind::Switch ? 0.85f : 1)});
    }
}

void row(Sheet& sheet, const Stop& stop, const Scene& s, float glide, bool isPreview) {
    const int count = countOf(stop);
    const float middle = middleOf(glide, count), whip = isPreview ? 0 : clamp(s.speed * 0.012f, -0.2f, 0.2f);
    if (count == 0) sheet.words("NOTHING HERE YET", 660, 890, 600, 26, {white, 0.7f * s.open}, Side::Middle);
    // There is only room for a few pictures at a time, and the chosen one comes first.
    Seen first;
    if (!isPreview && count) see(stop, stop.cursor, first), pictures::show(first.picture, 0, 0, 1, 1, 1, false);
    // From the outside to the inside, so that the chosen card is in front.
    const int near = static_cast<int>(glide + 0.5f);
    for (int far = 6; far >= 0; far--)
        for (int side = far ? -1 : 1; side <= 1; side += 2) {
            const int i = near + far * side;
            if (i < 0 || i >= count) continue;
            const float d = static_cast<float>(i) - glide, near1 = clamp(1 - size(d), 0, 1), focus = isPreview || s.onBar ? 0 : ease(near1);
            const float push = clamp(d, -1, 1) * (bigW - cardW) / 2 * (isPreview ? 0 : 1), late = size(d) * 0.09f;
            const float comes = ease(clamp(s.open * 1.5f - late, 0, 1)), turns = isPreview ? 1 : ease(clamp(s.turn * 1.5f - late, 0, 1));
            Card c;
            c.w = mix(cardW, bigW, focus), c.h = mix(cardH, bigH, focus);
            c.x = middle + d * pitch + push;
            c.y = floorY - c.h - 5 * focus + (1 - comes) * 90 + (1 - turns) * 46 * static_cast<float>(s.direction);
            c.focus = focus, c.alpha = comes * turns * (isPreview ? 0.72f : 1) * clamp(4.6f - size(c.x - 960) / 210, 0, 1);
            c.lean = lean + whip * (1 - 0.5f * focus);
            if (c.alpha < 0.02f) continue;
            Seen seen;
            see(stop, i, seen);
            card(sheet, c, seen, s, !isPreview && !s.onBar && i == stop.cursor);
        }
    if ((isPreview && !s.onBar) || count == 0) return;
    Seen seen;
    see(stop, stop.cursor, seen);
    if (s.onBar) Text(seen.hint) << tr(barHint);
    if (seen.hint[0]) {
        const float x = clamp(middle, 480, 1440);
        const float w = least(widthOf(seen.hint, 20) + 40, 940.0f), y = floorY - bigH - (s.hold > 0 ? 86 : 46), a = s.open * ease(s.turn);
        sheet.slab(x - w / 2, y, w, 34, lean, {dark, 0.72f * a});
        sheet.words(seen.hint, x - 450, y + 6, 900, 20, {white, 0.95f * a}, Side::Middle);
    }
    // In a long list that runs, the letter one is at.
    const float fast = clamp((size(s.speed) - 13) / 8, 0, 1);
    if (seen.isList && fast > 0) {
        char first[3] = {seen.name[0], static_cast<uint8_t>(seen.name[0]) == 0xc3 ? seen.name[1] : '\0', 0}, letter[4];
        shout(letter, first);
        sheet.slab(middle - 56, 640, 112, 112, lean, {theme().from, 0.9f * fast}, {theme().to, 0.9f * fast}, 14);
        sheet.words(letter, middle - 60, 646, 120, 74, {theme().ink, fast}, Side::Middle, Font::Heavy);
    }
}

void ground(Sheet& sheet, const Scene& s) {
    const float a = s.open, tabW = 1500 / static_cast<float>(countOf(s.path[0])), left = 210;
    const Theme& t = theme();
    // The search bar stands behind the tabs.
    constexpr float barX = 1732, barW = 150;
    if (s.onBar) sheet.slab(barX - 4, tabY - 4, barW + 8, tabH + 8, lean, {white, a}), sheet.slab(barX, tabY, barW, tabH, lean, {t.from, a}, {t.to, a});
    else sheet.slab(barX, tabY, barW, tabH, lean, {dark, 0.72f * a});
    sheet.icon(Icon::Search, barX + 14, tabY + 11, 20, {s.onBar ? t.ink : t.to, a});
    sheet.fit("SEARCH", barX + 40, tabY + 10, barW - 54, 20, {s.onBar ? t.ink : 0xd5d3df, a});
    sheet.slab(left - 78, tabY, 58, tabH, lean, {t.from, a}, {t.to, a});
    sheet.icon(Icon::Slipper, left - 64, tabY + 6, 30, {t.ink, a});
    if (s.depth <= 1) {
        const float at = s.depth == 0 ? s.glide : static_cast<float>(s.path[0].cursor);
        sheet.slab(left - 14, tabY, 1528, tabH, lean, {dark, 0.72f * a}, {dusk, 0.6f * a});
        if (!s.onBar) sheet.slab(left + at * tabW, tabY, tabW, tabH, lean, {t.from, a}, {t.to, a});
        if (s.depth == 0 && !s.onBar) sheet.slab(left + at * tabW, tabY + tabH + 3, tabW, 4, lean, {white, a});
        for (int i = 0; i < countOf(s.path[0]); i++) {
            Seen seen;
            see(s.path[0], i, seen);
            char name[48];
            shout(name, seen.name);
            const float on = s.onBar ? 0 : clamp(1 - size(static_cast<float>(i) - at), 0, 1);
            sheet.fit(name, left + static_cast<float>(i) * tabW + 8, tabY + 9, tabW - 16, 20, {blend(0xd5d3df, t.ink, on), a}, Side::Middle);
        }
        return;
    }
    // Deeper inside: the way that led here, and where we are.
    float x = left;
    for (int d = 1; d <= s.depth; d++) {
        char name[48];
        shout(name, titleOf(s.path[d]));
        const float w = widthOf(name, 20) + 40;
        if (d == s.depth) sheet.slab(x, tabY, w, tabH, lean, {t.from, a}, {t.to, a});
        else sheet.slab(x, tabY, w, tabH, lean, {dark, 0.78f * a});
        sheet.words(name, x, tabY + 9, w, 20, {d == s.depth ? t.ink : 0xd5d3df, a}, Side::Middle);
        x += w + 6;
    }
}

// What the buttons do, in a line of its own at the very bottom.
void buttons(Sheet& sheet, const Scene& s) {
    struct Hint { Icon icon; const char* text; };
    Hint hints[6];
    int n = 0;
    Seen r = {};
    if (s.count && !s.onBar) see(s.here(), s.here().cursor, r);
    const bool canChange = r.kind == RowKind::Dial || r.kind == RowKind::Pick || r.kind == RowKind::Spin, isUsual = s.isUsual;
    const char* const uses = r.isList ? "USE" : r.kind == RowKind::Folder || r.kind == RowKind::Browse ? "OPEN" : "SELECT";
    if (s.isEditing) {
        hints[n++] = {Icon::LeftRight, "CHANGE"}, hints[n++] = {Icon::UpDown, "DONE"};
    } else {
        hints[n++] = {Icon::LeftRight, "MOVE"};
        if (isUsual && canChange) hints[n++] = {Icon::UpDown, "CHANGE"};
        if (isUsual && s.here().catalog && s.count > 10) hints[n++] = {Icon::UpDown, "JUMP 10"};
        if (!(isUsual && canChange)) hints[n++] = {isUsual ? Icon::Cross : Icon::Up, uses};
        if (r.canBeQuick) hints[n++] = {Icon::Bolt, "HOLD: QUICK BUTTON"};
        if (r.isList) hints[n++] = {Icon::Star, isUsual ? "HOLD CROSS: FAVOURITE" : "HOLD UP: FAVOURITE"};
        hints[n++] = {isUsual ? Icon::Circle : Icon::Down, s.depth ? "BACK" : "CLOSE"};
    }
    char where[32];
    if (s.depth == 0) Text(where) << "CHANCLA";
    else Text(where) << s.here().cursor + (s.count > 0) << " / " << s.count;
    const float first = widthOf(where, 17) + 34;
    float w = 24 + first;
    for (int i = 0; i < n; i++) w += widthOf(hints[i].text, 17) + 48;
    float x = 960 - w / 2;
    const float y = tabY + tabH + 10;
    sheet.slab(x, y, w, 30, lean, {dark, 0.72f * s.open});
    x += 24;
    sheet.words(where, x, y + 5, first, 17, {theme().to, s.open});
    x += first;
    for (int i = 0; i < n; i++) {
        sheet.icon(hints[i].icon, x, y + 7, 16, {theme().to, s.open});
        sheet.words(hints[i].text, x + 23, y + 5, 260, 17, {white, 0.88f * s.open});
        x += widthOf(hints[i].text, 17) + 48;
    }
}

void answer(Sheet& sheet, const Scene& s) {
    const float comes = ease(s.saidAge * 7), a = comes * clamp((s.saidFor - s.saidAge) * 5, 0, 1);
    char what[100], value[100];
    shout(what, s.said), shout(value, s.saidValue);
    const float w1 = widthOf(what, 26) + 54, w2 = value[0] ? widthOf(value, 26) + 54 : 0, x = 960 - (w1 + w2) / 2 - (1 - comes) * 70;
    sheet.useLayer(1);
    sheet.slab(x, 62, w1, 50, lean, {dark, 0.86f * a});
    sheet.words(what, x, 73, w1, 26, {white, a}, Side::Middle);
    if (!w2) return;
    sheet.slab(x + w1 + 2, 62, w2, 50, lean, {theme().from, a}, {theme().to, a});
    sheet.words(value, x + w1 + 2, 73, w2, 26, {theme().ink, a}, Side::Middle);
}

}

void paintDeck(const Scene& s, Sheet& sheet) {
    if (s.open > 0) {
        if (s.depth == 0) {
            const Page* const page = s.path[0].page->rows[s.path[0].cursor].page;
            row(sheet, {page, nullptr, wayAll, 0, 0}, s, most(0.0f, least(3.0f, static_cast<float>(page->count - 1) / 2)), true);
        } else {
            row(sheet, s.here(), s, s.glide, false);
        }
        ground(sheet, s);
        buttons(sheet, s);
        if (s.isTyping) sheet.words("TYPE A PART OF THE NAME", 560, 730, 800, 26, {white, 0.9f}, Side::Middle);
    }
    if (s.said) answer(sheet, s);
}

// ---- List: such cards below each other
namespace {

constexpr float stackW = 500, rowH = 50, rowBig = 74, gap = 5, titleTop = 108, barTop = 180, barH = 36, stackTop = 226;
constexpr int stackRows = 11;

void rowCard(Sheet& sheet, float x, float y, float w, float h, float focus, float alpha, float leaning, const Seen& r, const Scene& s, bool isChosen) {
    const Theme& t = theme();
    const float a = alpha * (r.isReady ? 1 : 0.5f);
    if (focus > 0.05f) sheet.slab(x - 4 * focus, y - 4 * focus, w + 8 * focus, h + 8 * focus, leaning, {white, alpha * focus}, 14);
    if (isChosen) sheet.slab(x, y, w, h, leaning, {t.from, alpha}, {t.to, alpha}, 11);
    else sheet.slab(x, y, w, h, leaning, {dark, 0.8f * alpha}, {dusk, 0.66f * alpha}, 11);
    if (isChosen && s.punch > 0.01f) sheet.slab(x, y, w, h, leaning, {white, 0.75f * s.punch * alpha}, 11);
    const uint32_t ink = isChosen ? t.ink : white, soft = isChosen ? t.ink : grey, bright = isChosen ? t.ink : t.to;
    const float size_ = mix(22, 30, focus), ty = y + h / 2 - size_ * 0.62f, left = x + 26, right = x + w - 24;
    char name[100];
    shout(name, r.name);
    if (r.kind == RowKind::Line) return sheet.fit(r.name, left, y + h / 2 - 13, w - 50, 20, {ink, a});
    const float icon = mix(22, 30, focus);
    sheet.icon(r.isStarred ? Icon::Star : r.icon, left, y + (h - icon) / 2, icon, {bright, a});
    const float textAt = left + icon + 14, room = right - textAt;
    const auto half = [&](float share) { sheet.fit(name, textAt, ty, room * share, size_, {ink, a}); };
    if (r.kind == RowKind::Switch) {
        half(0.74f);
        const float pw = 62, ph = 28, px = right - pw, py = y + (h - ph) / 2;
        if (r.isOn) sheet.slab(px, py, pw, ph, lean, {isChosen ? t.ink : t.from, a}, {isChosen ? t.ink : t.to, a}, 6);
        else sheet.slab(px, py, pw, ph, lean, {isChosen ? t.ink : white, (isChosen ? 0.35f : 0.14f) * a}, 6);
        sheet.words(r.isOn ? "ON" : "OFF", px, py + 4, pw, 18, {isChosen ? white : r.isOn ? t.ink : grey, a}, Side::Middle);
    } else if (r.kind == RowKind::Dial) {
        half(0.55f);
        const float bw = room * 0.42f, bx = right - bw;
        sheet.fit(r.value, bx, y + h / 2 - 20, bw, 21, {bright, a}, Side::Right);
        sheet.slab(bx, y + h / 2 + 9, bw, 5, lean, {isChosen ? t.ink : white, 0.25f * a});
        sheet.slab(bx, y + h / 2 + 9, bw * r.part, 5, lean, {bright, a});
        if (isChosen) sheet.dot(bx + bw * r.part, y + h / 2 + 11.5f, 7, {white, a});
    } else if (r.kind == RowKind::Pick || r.kind == RowKind::Spin) {
        half(0.5f);
        const float vw = room * 0.47f, vx = right - vw;
        if (isChosen) {
            const float bounce = 2 * sine(s.time * 6);
            sheet.icon(Icon::Left, vx - bounce, y + h / 2 - 8, 16, {white, a});
            sheet.icon(Icon::Right, right - 16 + bounce, y + h / 2 - 8, 16, {white, a});
        }
        sheet.fit(r.value, vx + 20, y + h / 2 - 13, vw - 40, 21, {bright, a}, isChosen ? Side::Middle : Side::Right);
    } else if (r.kind == RowKind::Folder || r.kind == RowKind::Browse) {
        half(0.72f);
        sheet.icon(Icon::Right, right - 13, y + (h - 14) / 2, 14, {soft, 0.75f * a});
        sheet.fit(r.value, right - 130, y + h / 2 - 12, 108, 19, {soft, 0.85f * a}, Side::Right);
    } else {
        half(r.value[0] ? 0.62f : 1);
        if (r.value[0]) sheet.fit(r.value, right - room * 0.36f, y + h / 2 - 12, room * 0.36f, 19, {soft, 0.9f * a}, Side::Right);
    }
}

void buttonAt(Sheet& sheet, float& x, float y, Icon icon, const char* text, float alpha) {
    sheet.icon(icon, x, y + 9, 18, {theme().to, alpha});
    sheet.words(text, x + 25, y + 8, 200, 17, {white, 0.85f * alpha});
    x += widthOf(text, 17) + 44;
}

}

void paintStack(const Scene& s, Sheet& sheet) {
    const Theme& t = theme();
    const float a = s.open;
    if (a > 0) {
        const bool isRight = option::of(option::side) == 1;
        const float x = (isRight ? 1920 - 96 - stackW : 96) + (isRight ? 60 : -60) * (1 - ease(a)), rows = static_cast<float>(least(s.count, stackRows));
        const float first = clamp(s.glide - static_cast<float>(stackRows / 2), 0, static_cast<float>(most(0, s.count - stackRows)));
        const float grows = s.onBar ? 0 : rowBig - rowH, height = rows * (rowH + gap) + grows;
        // Where we are.
        char title[100], text[48];
        shout(title, titleOf(s.here()));
        sheet.slab(x, titleTop, stackW, 66, lean, {t.from, a}, {t.to, a}, 14);
        sheet.icon(Icon::Slipper, x + 24, titleTop + 12, 42, {t.ink, a});
        sheet.fit(title, x + 76, titleTop + 8, stackW - 200, 44, {t.ink, a * ease(s.turn)}, Side::Left, Font::Heavy);
        Text(text) << s.here().cursor + (s.count > 0) << " / " << s.count;
        sheet.words(text, x + stackW - 170, titleTop + 20, 146, 22, {t.ink, 0.85f * a}, Side::Right);
        if (s.depth > 1) sheet.fit(titleOf(s.path[s.depth - 1]), x + stackW - 200, titleTop + 4, 180, 15, {t.ink, 0.6f * a}, Side::Right);
        // The search bar: up from the first row.
        if (s.onBar) {
            sheet.slab(x - 4, barTop - 4, stackW + 8, barH + 8, lean, {white, a}, 10);
            sheet.slab(x, barTop, stackW, barH, lean, {blend(t.from, white, s.punch), a}, {t.to, a}, 8);
        } else {
            sheet.slab(x, barTop, stackW, barH, lean, {dark, 0.8f * a}, {dusk, 0.66f * a}, 8);
        }
        sheet.icon(Icon::Search, x + 26, barTop + 9, 19, {s.onBar ? t.ink : t.to, a});
        sheet.words(barText, x + 58, barTop + 7, stackW - 90, 20, {s.onBar ? t.ink : grey, a});
        if (!s.count) sheet.words("NOTHING HERE YET", x + 26, stackTop, stackW, 24, {white, 0.8f * a});
        const float whip = clamp(s.speed * 0.012f, -0.2f, 0.2f);
        Seen chosen = {};
        // The chosen one last, so that it lies over the others.
        for (int pass = 0; pass < 2; pass++)
            for (int i = static_cast<int>(first); i < s.count && static_cast<float>(i) < first + rows + 0.5f; i++) {
                const bool isChosen = i == s.here().cursor && !s.onBar;
                if (isChosen != (pass == 1)) continue;
                const float d = static_cast<float>(i) - s.glide, focus = s.onBar ? 0 : ease(clamp(1 - size(d), 0, 1)), place = static_cast<float>(i) - first;
                const float late = size(d) * 0.05f, comes = ease(clamp(a * 1.4f - late, 0, 1)) * ease(clamp(s.turn * 1.4f - late, 0, 1));
                const float edge = clamp(1 + place * 2, 0, 1) * clamp((rows - place) * 2 - 0.4f, 0, 1);
                // Rows below the chosen one move down, as it is higher than they are.
                const float y = stackTop + place * (rowH + gap) + (d > 0 ? least(d, 1.0f) * grows : 0);
                const float slide = (1 - ease(clamp(s.turn * 1.4f - late, 0, 1))) * 60 * static_cast<float>(s.direction);
                Seen r;
                see(s.here(), i, r);
                if (isChosen) chosen = r;
                const float out = 16 * focus * (isRight ? -1 : 1);
                rowCard(sheet, x + out + slide, y, stackW, mix(rowH, rowBig, focus), focus, comes * edge, lean * 0.7f + whip * 0.5f, r, s, isChosen);
                if (isChosen && s.hold > 0) sheet.arc(x + (isRight ? -46 : stackW + 46), y + rowBig / 2, 18, 6, 0, s.hold, {t.to, 1});
            }
        if (s.count > stackRows) {
            const float bar = isRight ? x + stackW + 18 : x - 22, part = rows / static_cast<float>(s.count);
            sheet.slab(bar, stackTop + first / static_cast<float>(s.count) * height, 4, most(22.0f, height * part), 0, {white, 0.6f * a});
        }
        // The game's picture of what is chosen stands beside the list.
        if (chosen.isList && chosen.picture) {
            const float px = isRight ? x - 200 : x + stackW + 200, py = clamp(stackTop + (s.glide - first) * (rowH + gap) + rowBig / 2, stackTop + 70, stackTop + height - 40);
            if (pictures::isReady(chosen.picture)) sheet.slab(px - 158, py - 88, 316, 176, lean * 0.6f, {dark, 0.82f * a}, {dusk, 0.7f * a}, 14);
            pictures::show(chosen.picture, px, py, chosen.isSquare ? 142 : 284, 142, a);
        }
        if (s.onBar) Text(chosen.hint) << tr(barHint);
        // What it does, and what the buttons do.
        const float more = linesOf(chosen.hint, stackW - 44, 18) > 1 ? 22 : 0;
        float below = stackTop + height + 8;
        if (chosen.hint[0] || s.isTyping) {
            sheet.slab(x, below, stackW, 36 + more, lean, {dark, 0.8f * a});
            sheet.lines(s.isTyping ? "Type a part of the name" : chosen.hint, x + 22, below + 8, stackW - 44, 18, {white, 0.92f * a});
        }
        below += more;
        sheet.slab(x, below + 41, stackW, 36, lean, {dark, 0.8f * a});
        float at = x + 22;
        const bool canChange = chosen.kind == RowKind::Dial || chosen.kind == RowKind::Pick || chosen.kind == RowKind::Spin;
        buttonAt(sheet, at, below + 41, s.isUsual ? Icon::Cross : Icon::Right, chosen.isList ? "USE" : "SELECT", a);
        buttonAt(sheet, at, below + 41, s.isUsual ? Icon::Circle : Icon::Left, s.depth ? "BACK" : "CLOSE", a);
        if (canChange && (s.isUsual || s.isEditing)) buttonAt(sheet, at, below + 41, Icon::LeftRight, "CHANGE", a);
        if (s.isUsual && s.here().catalog && s.count > 10) buttonAt(sheet, at, below + 41, Icon::LeftRight, "JUMP 10", a);
        if (chosen.canBeQuick) buttonAt(sheet, at, below + 41, Icon::Bolt, "HOLD: QUICK BUTTON", a);
        if (chosen.isList) buttonAt(sheet, at, below + 41, s.isUsual ? Icon::Cross : Icon::Right, "HOLD: FAVOURITE", a);
    }
    if (s.said) answer(sheet, s);
}

// Eight places around the middle of the screen, from the top and to the right.
void paintWheel(const WheelScene& w, Sheet& sheet) {
    constexpr float x = 960, y = 540, outer = 290, thick = 150;
    const Theme& t = theme();
    const float a = ease(w.open), grow = 0.86f + 0.14f * a;
    sheet.useLayer(1);
    for (int i = 0; i < Saved::wheelPlaces; i++) {
        const Seen& p = w.place[i];
        const bool isChosen = i == w.chosen, isFree = !p.name[0];
        const float at = static_cast<float>(i) / Saved::wheelPlaces, half = 0.5f / Saved::wheelPlaces - 0.004f, radius = (outer + (isChosen ? 16 : 0)) * grow;
        sheet.arc(x, y, radius, thick * grow, at - half, at + half, isChosen ? Color{t.from, 0.95f * a} : Color{dark, 0.8f * a});
        if (p.isOn && !isChosen) sheet.arc(x, y, radius, 7, at - half, at + half, {t.to, a});
        const float middle = radius - thick * grow / 2, px = x + sine(at * 2 * pi) * middle, py = y - cosine(at * 2 * pi) * middle, strong = a * (isFree || !p.isReady ? 0.45f : 1);
        sheet.icon(isFree ? Icon::Plus : p.icon, px - 19, py - 32, 38, {isChosen ? t.ink : t.to, strong});
        sheet.fit(isFree ? "free" : p.name, px - 62, py + 12, 124, 19, {isChosen ? t.ink : white, strong}, Side::Middle);
    }
    sheet.dot(x, y, 122 * grow, {dark, 0.72f * a});
    if (w.chosen < 0) return sheet.words("RIGHT STICK", x - 110, y - 12, 220, 21, {grey, a}, Side::Middle);
    const Seen& p = w.place[w.chosen];
    sheet.fit(p.name[0] ? p.name : "free", x - 104, y - 26, 208, 27, {white, a}, Side::Middle);
    if (p.value[0]) sheet.words(p.value, x - 104, y + 8, 208, 21, {t.to, a}, Side::Middle);
}

void paintScores(const Scene& s, Sheet& sheet) {
    sheet.useLayer(1);
    // On the other side than the list.
    const float at = option::of(option::side) == 1 || option::of(option::layout) == option::deck ? 96 : 1500;
    float y = 190;
    int big = 0;
    for (int i = 0; i < s.scores; i++) {
        const Score& score = s.score[i];
        char name[48];
        shout(name, score.name);
        if (score.isBig) {
            const float w = widthOf(score.value, 74) + 90, top = 132 + static_cast<float>(big++) * 128;
            sheet.slab(960 - w / 2, top, w, 86, lean, {theme().from, 0.94f}, {theme().to, 0.94f}, 14);
            sheet.words(score.value, 960 - w / 2, top + 2, w, 66, {theme().ink, 1}, Side::Middle, Font::Heavy);
            sheet.words(name, 660, top + 90, 600, 22, {white, 1}, Side::Middle);
            continue;
        }
        const float w = widthOf(name, 19) + 34, v = widthOf(score.value, 25) + 40;
        sheet.slab(at, y, w, 38, lean, {dark, 0.8f});
        sheet.words(name, at, y + 8, w, 19, {grey, 1}, Side::Middle);
        sheet.slab(at + 2 + w, y, v, 38, lean, {dusk, 0.86f});
        sheet.words(score.value, at + 2 + w, y + 4, v, 25, {white, 1}, Side::Middle);
        y += 44;
    }
}

}
