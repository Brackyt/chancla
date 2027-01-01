// The look that comes first: one calm panel at the side. Rows never change their place or their size, and the bright colour
// only says three things: the title, the chosen row, and what is on.
#include "look.h"
#include "pictures.h"

namespace chancla {

namespace {

constexpr uint32_t white = 0xffffff, dark = 0x13121a, ink = 0x12121a, grey = 0xb4b2c0, quiet = 0x8b8997, off = 0x4a4855, knob = 0xc9c7d3;
constexpr float w = 500, top = 62, head = 74, bar = 42, line = 42, over = 30, in = 24, iconAt = 24, nameAt = 58, most_ = 15 * line + 3 * over;

constexpr Theme themes[] = {{0xff5a3c, 0xffb545, 0x24070a}, {0xc6f51a, 0xf2ff5e, 0x141a00}, {0x24d3c5, 0x6bf7e4, 0x02201e}, {0xff3d9a, 0xff8ad1, 0x2a0016}, {0x7a5cff, 0x4fc3ff, 0x080322}};

// The top of a text that stands in the middle of a row.
constexpr float textTop(float y, float size) { return y + line / 2 - size * 0.62f; }

// Where the rows stand. A page may have headings, and each of them moves what is below it down.
class Places {
public:
    Places(const Stop& stop, int count) : page_(stop.page), count_(count) {}
    float topOf(int row) const {
        float y = static_cast<float>(row) * line;
        for (int i = 1; page_ && i <= row && i < page_->count; i++) y += page_->rows[i].above ? over : 0;
        return y;
    }
    const char* above(int row) const { return page_ && row ? page_->rows[row].above : nullptr; }
    float all() const { return topOf(count_ - 1) + line; }
    float height() const { return least(most(all(), line), most_); }
    // How far the list has run when this row is chosen: the chosen one in the middle, and a whole row at the top.
    float runs(int row) const {
        if (all() <= most_) return 0;
        const float wanted = least(topOf(row) + line / 2 - most_ / 2, all() - most_);
        int first = before(wanted);
        while (first < count_ - 1 && topOf(first) < wanted - 0.5f) first++;
        return topOf(first);
    }
    // A row that is surely not below this height, to begin with. Only pages have headings, and they are short.
    int before(float y) const { return page_ ? 0 : most(0, static_cast<int>(y / line)); }
    // The same between two rows, for the way there.
    float at(float glide, bool isRun) const {
        const float g = clamp(glide, 0, static_cast<float>(most(0, count_ - 1)));
        const int row = static_cast<int>(g), next = least(row + 1, count_ - 1);
        return mix(isRun ? runs(row) : topOf(row), isRun ? runs(next) : topOf(next), g - static_cast<float>(row));
    }

private:
    const Page* page_;
    int count_;
};

// Everything of a value ends at the same edge.
void valueOf(Sheet& sheet, const Seen& r, float right, float y, bool isChosen, const Scene& s, float a) {
    const Theme& t = theme();
    const uint32_t soft = isChosen ? ink : grey;
    const float middle = y + line / 2;
    if (r.kind == RowKind::Switch) {
        constexpr float wide = 44, high = 24;
        sheet.box(right - wide, middle - high / 2, wide, high, {r.isOn ? isChosen ? ink : t.from : isChosen ? blend(t.to, ink, 0.45f) : off, a}, high / 2);
        sheet.dot(right - (r.isOn ? high / 2 : wide - high / 2), middle, 9, {r.isOn ? white : isChosen ? blend(t.to, white, 0.6f) : knob, a});
    } else if (r.kind == RowKind::Dial) {
        constexpr float wide = 110, room = 84;
        const float x = right - room - wide;
        sheet.box(x, middle - 2, wide, 4, {isChosen ? ink : off, (isChosen ? 0.3f : 1) * a}, 2);
        sheet.box(x, middle - 2, wide * r.part, 4, {isChosen ? ink : t.from, a}, 2);
        if (isChosen) sheet.dot(x + wide * r.part, middle, s.isEditing ? 9 : 7, {ink, a});
        sheet.fit(r.value, right - room + 8, textTop(y, 21), room - 8, 21, {soft, a}, Side::Right);
    } else if (r.kind == RowKind::Folder || r.kind == RowKind::Browse) {
        sheet.icon(Icon::Right, right - 11, middle - 6, 12, {isChosen ? ink : quiet, a});
        sheet.fit(r.value, right - 130, textTop(y, 19), 108, 19, {soft, a}, Side::Right);
    } else if (r.value[0]) {
        const bool canChange = r.kind == RowKind::Pick || r.kind == RowKind::Spin, isOpen = canChange && isChosen && (s.isEditing || s.isUsual);
        const float room = isOpen ? 196 : 220, edge = isOpen ? right - 24 : right, wide = least(widthOf(r.value, 21), room);
        if (isOpen) sheet.icon(Icon::Right, right - 12, middle - 6, 12, {ink, a}), sheet.icon(Icon::Left, edge - wide - 26, middle - 6, 12, {ink, a});
        sheet.fit(r.value, edge - room, textTop(y, r.isList ? 18 : 21), room, r.isList ? 18 : 21, {soft, a}, Side::Right);
    }
}

// The line under the title: in the main menu the search bar, everywhere else the way that led here.
void under(Sheet& sheet, const Scene& s, float x, float a) {
    const float y = top + head;
    const Theme& t = theme();
    char text[100];
    if (s.depth == 0) {
        if (s.onBar) sheet.box(x, y, w, bar, {blend(blend(t.from, t.to, 0.7f), white, 0.6f * s.punch), a});
        sheet.icon(Icon::Search, x + iconAt, y + 12, 19, {s.onBar ? ink : grey, a});
        sheet.words(barText, x + nameAt, textTop(y, 20), w - 160, 20, {s.onBar ? ink : grey, a});
    } else {
        Text(text) << (s.depth > 1 ? titleOf(s.path[s.depth - 1]) : tr("Main menu")) << " / " << titleOf(s.here());
        sheet.fit(text, x + in, textTop(y, 18), w - 140, 18, {grey, a * ease(s.turn)});
    }
    Text(text) << s.here().cursor + (s.count > 0) << " / " << s.count;
    if (!s.onBar) sheet.words(text, x + w - in - 110, textTop(y, 18), 110, 18, {grey, a}, Side::Right);
    sheet.box(x, y + bar - 1, w, 1, {white, 0.1f * a});
}

}

const Theme& theme() {
    const int n = option::of(option::accent);
    return themes[n >= 0 && n < size(themes) ? n : 0];
}

void paintPanel(const Scene& s, Sheet& sheet) {
    const Theme& t = theme();
    const float a = s.open;
    if (a > 0) {
        const bool isLeft = option::of(option::side) == 0;
        const float x = (isLeft ? 96 : 1920 - 96 - w) + (isLeft ? -40 : 40) * (1 - ease(a)), turn = ease(s.turn);
        const Places places(s.here(), s.count);
        const float height = places.height(), list = top + head + bar + 6, run = places.at(s.glide, true), right = x + w - in;
        Seen chosen = {};
        if (s.count && !s.onBar) see(s.here(), s.here().cursor, chosen);
        const char* const hint = s.isTyping ? "Type a part of the name" : s.onBar ? barHint : chosen.hint;
        const float foot = list + height + 6, buttons = foot + (linesOf(hint, w - 2 * in, 18) > 1 ? 62 : 40), end = buttons + 38;
        sheet.box(x, top, w, end - top, {dark, 0.93f * a}, 10);
        sheet.boxBlend(x, top, w, head, {t.from, a}, {t.to, a}, 10);
        sheet.boxBlend(x, top + head - 12, w, 12, {t.from, a}, {t.to, a}); // straight where the list begins
        sheet.icon(Icon::Slipper, x + 20, top + 15, 44, {t.ink, a});
        sheet.fit(titleOf(s.here()), x + 76, top + 13, w - 100, 42, {t.ink, a * turn}, Side::Left, Font::Heavy);
        under(sheet, s, x, a);
        if (!s.count) sheet.words("Nothing here yet", x + in, textTop(list, 21), w, 21, {grey, a});
        if (s.count && !s.onBar) sheet.box(x, clamp(list + places.at(s.glide, false) - run, list, list + height - line), w, line, {blend(blend(t.from, t.to, 0.7f), white, 0.6f * s.punch), a});
        // The chosen one comes first, so that it is never the one for which there is no room.
        const float shift = 22 * (1 - turn) * static_cast<float>(s.direction);
        const auto row = [&](int i) {
            const float y = list + places.topOf(i) - run;
            if (y > list + height - line + 2) return false;
            const char* const heading = places.above(i);
            if (heading && *heading && y - over > list - 2) sheet.words(heading, x + in + shift, y - over + 8, w - 2 * in, 16, {quiet, a * turn});
            if (y < list - 2) return true;
            Seen r;
            see(s.here(), i, r);
            const bool isChosen = i == s.here().cursor && !s.onBar;
            const float strong = a * turn * (r.isReady ? 1 : 0.4f);
            if (r.kind == RowKind::Line) return sheet.fit(r.name, x + in + shift, textTop(y, 19), w - 2 * in, 19, {isChosen ? ink : white, strong}), true;
            const float room = r.kind == RowKind::Switch ? 330 : r.kind == RowKind::Dial ? 210 : r.isList || r.kind == RowKind::Pick || r.kind == RowKind::Spin || (r.value[0] && r.kind != RowKind::Folder && r.kind != RowKind::Browse) ? 196 : r.value[0] ? 270 : 390;
            sheet.icon(r.isStarred ? Icon::Star : r.icon, x + iconAt + shift, y + 11, 20, {isChosen ? ink : grey, strong});
            sheet.fit(r.name, x + nameAt + shift, textTop(y, 23), r.isList ? 240 : room, 23, {isChosen ? ink : white, strong});
            valueOf(sheet, r, right, y, isChosen, s, strong);
            return true;
        };
        if (s.count && !s.onBar) row(s.here().cursor);
        for (int i = places.before(run); i < s.count; i++)
            if ((s.onBar || i != s.here().cursor) && !row(i)) break;
        if (places.all() > most_ + 1) {
            const float all = places.all();
            sheet.box(x + w - 5, list + run / all * height, 3, most(20.0f, height * most_ / all), {white, 0.35f * a}, 1.5f);
        }
        if (chosen.isList && chosen.picture) {
            const float px = isLeft ? x + w + 180 : x - 180, py = clamp(list + places.at(s.glide, false) - run + line / 2, list + 84, list + height);
            if (pictures::isReady(chosen.picture)) sheet.box(px - 162, py - 84, 324, 168, {dark, 0.9f * a}, 10);
            pictures::show(chosen.picture, px, py, chosen.isSquare ? 152 : 304, 152, a);
        }
        if (s.hold > 0) sheet.box(x, clamp(list + places.at(s.glide, false) - run, list, list + height - line) + line - 4, w * s.hold, 4, {ink, a});
        // What it does, and what the buttons do.
        sheet.box(x, foot, w, 1, {white, 0.1f * a});
        sheet.lines(hint, x + in, foot + 11, w - 2 * in, 18, {white, 0.9f * a});
        float at = x + in;
        const auto tell = [&](Icon icon, const char* what) {
            sheet.icon(icon, at, buttons + 9, 15, {t.to, a});
            sheet.words(what, at + 21, buttons + 7, 180, 16, {grey, a});
            at += 42 + widthOf(what, 16);
        };
        const bool canChange = chosen.kind == RowKind::Dial || chosen.kind == RowKind::Pick || chosen.kind == RowKind::Spin;
        tell(s.isUsual ? Icon::Cross : Icon::Right, chosen.isList ? "Use" : "Select");
        tell(s.isUsual ? Icon::Circle : Icon::Left, s.depth ? "Back" : "Close");
        if (canChange && (s.isUsual || s.isEditing)) tell(Icon::LeftRight, "Change");
        if (s.isUsual && s.here().catalog && s.count > 10) tell(Icon::LeftRight, "Jump 10");
        if (chosen.canBeQuick) tell(Icon::Bolt, "Hold: quick button");
        if (chosen.isList) tell(Icon::Star, "Hold: favourite");
        if (s.depth == 0 && !s.onBar) tell(Icon::Up, "Search");
    }
    if (s.said) {
        const float comes = ease(s.saidAge * 7), fade = comes * clamp((s.saidFor - s.saidAge) * 5, 0, 1);
        const float w1 = widthOf(s.said, 25), w2 = widthOf(s.saidValue, 25), left = 960 - (w1 + w2 + 14) / 2;
        sheet.useLayer(1);
        sheet.box(left - 28, 966, w1 + w2 + 70, 48, {dark, 0.9f * fade}, 10);
        sheet.words(s.said, left, 977, w1 + 20, 25, {white, fade});
        sheet.words(s.saidValue, left + w1 + 14, 977, w2 + 30, 25, {t.to, fade});
    }
}

}
