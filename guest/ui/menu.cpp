#include "look.h"
#include "parts.h"
#include "powers.h"

// THE CONTROLS, all in this one place. While the menu is open these buttons are its own; sticks, triggers, L1, R1, Square
// and Triangle always stay with the game, so one can walk, drive, aim and shoot with the menu open.
//
//                      Usual (at first)                       D-pad only (a switch in Settings)
//                      Deck               List, Classic       Deck                   List, Classic
//   another row        Left / Right       Up / Down           Left / Right           Up / Down
//   select             Cross              Cross               Up                     Right
//   back, close        Circle             Circle              Down                   Left
//   change a value     Up / Down          Left / Right        select, Left / Right,  select, Left / Right,
//                                                             Up or Down when done   Up or Down when done
//   10 at once, lists  Up / Down          Left / Right        -                      -
//   favourite          hold select, in a list: the same in all of them
//   close at once      hold back: the same in all of them
//   scroll, or change  hold the arrow, faster and faster: the same in all of them
//   open and close     R1 + D-pad Down (or Down twice, or L1 + Down: Settings)
//   quick buttons      menu closed: R1 + Up, Right or Left, each with a switch or an action. Hold select on its row to set it
//   quick toy          menu closed: Left twice, the toy chosen in Settings
//   touch pad          slide a finger to run through a list

namespace chancla {

void Row::value(Text& out) const {
    if (kind == RowKind::Switch) out << (*number ? "On" : "Off");
    if (kind == RowKind::Dial) out << *number << unit;
    if (kind == RowKind::Pick && *number == 0 && tell) { // what is there already, when that is known
        const int before = out.size();
        if (tell(which, out); out.size() > before) return;
    }
    if (kind == RowKind::Pick) out << names[*number >= 0 && *number < nameCount ? *number : 0];
    if (tell && kind != RowKind::Pick) tell(which, out);
}

namespace {

enum Command : uint32_t { previous = 1, following = 2, in = 4, out = 8 };

constexpr int deepest = 10;
constexpr uint64_t longPress = 700;
constinit Stop path[deepest] = {{&tabs, nullptr, wayAll, 0, 0}};
constinit View view = {}; // of the list on top; only one is seen at a time
int depth;
bool opened, isEditing;
float openness, glide, speed, turning = 1, punch, slide;
int direction = 1;
char said[96], saidValue[96];
float saidFor;
uint64_t saidAt, lastMs, repeatAt, inSince, outSince, closedAt, startMs;
uint32_t repeating, repeats;
bool waitForRelease;
constinit Score scores[6] = {};
int scoreCount;

Stop& here() { return path[depth]; }
bool isEntries(const Stop& s) { return s.catalog && s.way != wayGroups && s.way != wayMakes; }
bool isUsual() { return option::of(option::padOnly) == 0; }
bool isDownwards() { return option::of(option::layout) != option::deck; } // the rows are below each other
uint32_t ours() { return isUsual() ? button::arrows | button::cross | button::circle : button::arrows; }

void close() {
    opened = isEditing = false;
    closedAt = nowMs();
}

struct Been { const Page* page; int cursor; };
constinit Been beenAt[72] = {}; // where the cursor was on each page
int& lastOn(const Page* page) {
    for (Been& b : beenAt) {
        if (!b.page) b.page = page;
        if (b.page == page) return b.cursor;
    }
    return beenAt[0].cursor;
}

void go(int to) {
    if (here().page && depth) lastOn(here().page) = here().cursor;
    slotMode = 0;
    direction = to > depth ? 1 : -1;
    depth = to;
    turning = 0;
    isEditing = false;
    if (isEntries(here())) {
        view.fill(*here().catalog, here().way, here().which);
        if (here().cursor >= view.count) here().cursor = most(0, view.count - 1);
    }
    glide = static_cast<float>(here().cursor);
}

void enter(const Stop& stop) {
    if (depth + 1 >= deepest) return;
    path[depth + 1] = stop;
    go(depth + 1);
}

// Nothing is wrong when a row only needs something else first. Only what the game does not have is a problem.
void tellWhyNot(const Row& row) { row.fitsNow() ? problem("N1", row.name, "not in this version of the game") : sayLonger(row.name, row.why); }

void tellValue(const Row& row) {
    if (row.onceOn && row.kind == RowKind::Switch && *row.number) return sayLonger(row.name, row.onceOn);
    char value[48];
    Text text(value);
    row.value(text);
    say(row.name, value);
}

// Should the game close, the loader tells what was chosen last, and whether that was still at work.
void noteAction(const char* name) {
    Link& l = link();
    Text(l.action) << name;
    l.actionFrame = l.frames;
    report("chosen: ", name);
}
struct Acting {
    Acting() { post(link().doing, Link::doingAction); }
    ~Acting() { post(link().doing, 0u); }
};

void change(const Row& row, int by) {
    if (row.kind == RowKind::Dial) {
        const int next = *row.number + by * row.step;
        *row.number = next < row.low ? row.low : next > row.high ? row.high : next;
    } else if (row.kind == RowKind::Pick) {
        *row.number = (*row.number + by + row.nameCount) % row.nameCount;
    } else {
        const Acting acting;
        row.spin(row.which, by);
    }
    const Acting acting;
    if (row.changed) row.changed();
}

void useEntry() {
    const Catalog& c = *here().catalog;
    if (here().cursor >= view.count) return;
    const int row = view.row[here().cursor];
    punch = 1;
    remember(c, row);
    noteAction(c.name(row));
    const Acting acting;
    c.use(row);
}

// A switch or an action, from its row or from a quick button.
void doRow(const Row& row) {
    if (!row.isReady()) return tellWhyNot(row);
    noteAction(row.name);
    if (row.kind == RowKind::Switch) {
        *row.number = !*row.number;
        if (row.changed) {
            const Acting acting;
            row.changed();
        }
        return tellValue(row);
    }
    const Acting acting;
    row.run ? row.run() : row.use(row.which);
}

// ---- the quick buttons
struct Quick { uint32_t button; const char* name; int option; };
constexpr Quick quicks[] = {{button::up, "R1 + D-pad Up", option::quickUp}, {button::right, "R1 + D-pad Right", option::quickRight}, {button::left, "R1 + D-pad Left", option::quickLeft}};

bool canBeQuick(const Row& row) { return (row.kind == RowKind::Switch || row.kind == RowKind::Act) && row.use != clearQuick; }
// Of its page and its name, so that it is still the same row in a later build.
int numberOf(const Page& page, const Row& row) { return quickNumber(page.title, row.name); }
const Row* rowOf(int number, const Page& page, int deep = 0) {
    for (int i = 0; i < page.count; i++) {
        const Row& row = page.rows[i];
        if (canBeQuick(row) && numberOf(page, row) == number) return &row;
        if (row.kind != RowKind::Folder || deep >= deepest) continue;
        if (const Row* const found = rowOf(number, *row.page, deep + 1)) return found;
    }
    return nullptr;
}
const Quick* quickOf(const Page& page, const Row& row) {
    const int number = canBeQuick(row) ? numberOf(page, row) : 0;
    for (const Quick& q : quicks)
        if (number && option::of(q.option) == number) return &q;
    return nullptr;
}
// Each time that select is held it goes on to the next one that is free, and after the last one it has none.
void nextQuick(const Page& page, const Row& row) {
    const Quick* const now = quickOf(page, row);
    const Saving saving;
    if (now) option::of(now->option) = 0;
    punch = 1;
    for (const Quick* q = now ? now + 1 : quicks; q < quicks + size(quicks); q++)
        if (!option::of(q->option)) return option::of(q->option) = numberOf(page, row), say(row.name, q->name);
    now ? say(row.name, "no quick button any more") : say(row.name, "all three are taken: Settings, Quick buttons");
}
uint32_t quickArrows() {
    uint32_t arrows = 0;
    for (const Quick& q : quicks) arrows |= option::of(q.option) ? q.button : 0;
    return arrows;
}
bool quickPressed(uint32_t fresh, uint32_t held) {
    if (!(held & button::r1)) return false;
    for (const Quick& q : quicks) {
        const int number = option::of(q.option);
        if (!number || !(fresh & q.button)) continue;
        if (const Row* const row = rowOf(number, tabs)) {
            doRow(*row);
            if (option::of(option::keepOn)) option::save();
        }
        else option::of(q.option) = 0; // a row that this build does not have
        return true;
    }
    return false;
}

void choose() {
    const Stop& stop = here();
    if (stop.catalog) {
        if (countOf(stop) == 0) return;
        return enter({nullptr, stop.catalog, stop.way == wayGroups ? wayGroup : wayMake, stop.cursor, 0});
    }
    const Row& row = stop.page->rows[stop.cursor];
    if (row.kind == RowKind::Line) return;
    punch = 1;
    if (row.kind == RowKind::Switch || row.kind == RowKind::Act) return doRow(row);
    if (!row.isReady()) return tellWhyNot(row);
    noteAction(row.name);
    switch (row.kind) {
    case RowKind::Folder: return enter({row.page, nullptr, wayAll, 0, lastOn(row.page)});
    case RowKind::Browse:
        if (row.which == waySearch) {
            if (!keyboard::open("Search")) say("Search", "the keyboard does not open right now");
            return;
        }
        if (countOf(*row.catalog, static_cast<Way>(row.which), 0) == 0 && row.which != wayGroups && row.which != wayMakes)
            return say(row.name, row.which == wayFavourites ? "hold the button on an entry to add it" : "nothing here yet");
        return enter({nullptr, row.catalog, static_cast<Way>(row.which), 0, 0});
    case RowKind::Fact: return;
    default: isUsual() ? change(row, 1) : void(isEditing = true);
    }
}

void favourite() {
    const Catalog& c = *here().catalog;
    if (here().cursor >= view.count) return;
    const int row = view.row[here().cursor];
    const bool wasOne = isFavourite(c, row), isNow = toggleFavourite(c, row);
    punch = 1;
    say(c.name(row), isNow ? "favourite" : wasOne ? "no favourite any more" : "no room, 64 is the most");
}

void move(int by, bool isFresh) {
    const int count = countOf(here());
    if (count == 0) return;
    int to = here().cursor + by;
    // A held button stops at the end, a new press goes on at the other one.
    if (to < 0) to = isFresh && by == -1 ? count - 1 : 0;
    if (to >= count) to = isFresh && by == 1 ? 0 : count - 1;
    if (to - here().cursor > count / 2 && isFresh && count > 9) glide += static_cast<float>(count);
    if (here().cursor - to > count / 2 && isFresh && count > 9) glide -= static_cast<float>(count);
    here().cursor = to;
}

uint32_t commandsOf(uint32_t buttons) {
    uint32_t to = 0;
    if (isUsual()) {
        if (buttons & (isDownwards() ? button::up : button::left)) to |= previous;
        if (buttons & (isDownwards() ? button::down : button::right)) to |= following;
        if (buttons & button::cross) to |= in;
        if (buttons & button::circle) to |= out;
        return to;
    }
    const bool c = isDownwards();
    if (buttons & (c ? button::up : button::left)) to |= previous;
    if (buttons & (c ? button::down : button::right)) to |= following;
    if (buttons & (c ? button::right : button::up)) to |= in;
    if (buttons & (c ? button::left : button::down)) to |= out;
    return to;
}

// A held direction counts again and again after a moment, faster and faster.
uint32_t repeated(uint32_t fresh, uint32_t held, uint64_t now) {
    constexpr uint64_t first = 300;
    if (fresh & button::arrows) {
        repeating = fresh & button::arrows, repeats = 0;
        repeatAt = now + first;
        return 0;
    }
    repeating &= held;
    if (!repeating || now < repeatAt) return 0;
    repeats++;
    repeatAt = now + (repeats < 6 ? 100 : repeats < 20 ? 60 : 33);
    return repeating;
}

int strideOf(uint32_t times) { return countOf(here()) > 60 && times > 24 ? 1 + static_cast<int>(times - 24) / 16 : 1; }

void edit(uint32_t fresh, uint32_t again) {
    const Row& row = here().page->rows[here().cursor];
    const uint32_t now = fresh | again;
    if (now & button::left) change(row, -1);
    if (now & button::right) change(row, 1);
    if (fresh & (button::up | button::down)) {
        isEditing = false;
        if (isDownwards()) move(fresh & button::up ? -1 : 1, true);
    }
}

// The two arrows across the rows in the usual controls: less and more, or ten rows at once in a long list.
void across(uint32_t fresh, uint32_t again) {
    const uint32_t now = fresh | again;
    const uint32_t more = isDownwards() ? button::right : button::up, less = isDownwards() ? button::left : button::down;
    const int by = now & more ? 1 : now & less ? -1 : 0;
    if (!by) return;
    const Stop& stop = here();
    if (!stop.page) return move(by * least(10, most(1, countOf(stop) / 3)), false);
    const Row& row = stop.page->rows[stop.cursor];
    if (row.kind != RowKind::Dial && row.kind != RowKind::Pick && row.kind != RowKind::Spin) return;
    if (!row.isReady()) return fresh ? tellWhyNot(row) : void();
    if (fresh) noteAction(row.name);
    change(row, by);
}

void navigate(uint32_t fresh, uint32_t held, uint64_t now) {
    // 0.7 s, so that a press while driving is not taken for it.
    const uint32_t again = repeated(fresh, held, now);
    if (isEditing) return edit(fresh, again);
    const uint32_t c = commandsOf(fresh), r = commandsOf(again), h = commandsOf(held);
    const int step = strideOf(repeats);
    if (isUsual()) across(fresh, again);
    if ((c | r) & previous) move(c & previous ? -1 : -step, (c & previous) != 0);
    if ((c | r) & following) move(c & following ? 1 : step, (c & following) != 0);
    // A long press makes an entry of a list a favourite, and gives a switch or an action a quick button. So where that is
    // possible, a short press counts when it ends.
    const Row* const row = here().page ? &here().page->rows[here().cursor] : nullptr;
    if (c & in) {
        if (isEntries(here()) || (row && canBeQuick(*row))) inSince = now;
        else return choose();
    }
    if ((c | r) & (previous | following)) inSince = 0;
    if (inSince) {
        if (!(h & in)) {
            inSince = 0;
            row ? choose() : useEntry();
        } else if (now - inSince > longPress) {
            inSince = 0;
            row ? nextQuick(*here().page, *row) : favourite();
        }
    }
    if (c & out) {
        outSince = now;
        depth ? go(depth - 1) : close();
    }
    if (!(h & out)) outSince = 0;
    if (outSince && now - outSince > longPress && opened) outSince = 0, close();
}

void slideThrough() {
    float x, y;
    pad::takeSlide(x, y);
    if (!opened || isEditing || !option::of(option::glide)) return void(slide = 0);
    const float count = static_cast<float>(countOf(here()));
    slide += (isDownwards() ? y : x) * (12 + clamp(count, 0, 300) * 0.25f);
    const int steps = static_cast<int>(slide);
    if (steps) move(steps, false), slide -= static_cast<float>(steps);
}

void openMenu() {
    opened = true, inSince = outSince = 0, repeating = 0, waitForRelease = true;
    if (isEntries(here())) go(depth);
    turning = 1;
}

// Two short taps on one button. The game gets the first one, where it does next to nothing: Down shows the map for a
// moment, Left blinks. The second is ours, and hidden from the game from its first moment on.
class DoubleTap {
public:
    constexpr explicit DoubleTap(uint32_t button) : button_(button) {}
    bool isDone(uint32_t fresh, uint32_t held, uint64_t now) {
        constexpr uint64_t between = 380;
        if (tapAt_ && now - tapAt_ > between) tapAt_ = 0;
        if (tapAt_ && !(held & button_) && !(fresh & button_)) isArmed_ = true;
        if (!tapAt_) isArmed_ = false;
        if (!(fresh & button_)) return false;
        if (isArmed_) return tapAt_ = 0, isArmed_ = false, true;
        tapAt_ = now - closedAt > 500 && !(held & ~button_ & (button::r1 | button::l1 | button::l2 | button::arrows)) ? now : 0;
        return false;
    }
    uint32_t hidden() const { return isArmed_ ? button_ : 0; }

private:
    uint32_t button_;
    uint64_t tapAt_ = 0;
    bool isArmed_ = false;
};
constinit DoubleTap openTap(button::down), quickTap(button::left);

void handle(uint64_t now) {
    const uint32_t held = pad::held(), fresh = pad::takePressed();
    if (keyboard::isOpen()) waitForRelease = true;
    if (waitForRelease) {
        slideThrough();
        if (!keyboard::isOpen() && !(held & (button::arrows | button::cross | button::circle | button::r1 | button::l1))) waitForRelease = false;
        pad::keepFromGame(opened ? ours() : 0);
        return;
    }
    const int how = option::of(option::opensWith);
    const uint32_t combo = (how == 2 ? button::l1 : button::r1) | button::down;
    const bool isCombo = how != 1 && (fresh & combo) && (held & combo) == combo;
    if (isCombo && opened) {
        close();
    } else if (opened) {
        navigate(fresh, held, now);
    } else {
        const bool opens = openTap.isDone(fresh, held, now), isQuick = quickTap.isDone(fresh, held, now);
        if (isCombo || (how == 1 && opens)) openMenu();
        else if (quickPressed(fresh, held)) {}
        else if (isQuick) quickAction();
    }
    slideThrough();
    // With R1 held, the arrows that mean something to us are hidden before they are pressed.
    const uint32_t withR1 = !(held & button::r1) ? 0 : quickArrows() | (how == 0 ? button::down : 0);
    pad::keepFromGame(opened ? ours() : withR1 | (how == 1 ? openTap.hidden() : 0) | (option::of(option::quick) ? quickTap.hidden() : 0));
    // Also the press that closed it: the game sees none of it.
    if (opened) pad::keepUntilReleased(ours());
}

// Goes a part of the way in each frame, the same at any frame rate.
float approach(float from, float to, float seconds, float rate) {
    const float next = from + (to - from) * clamp(seconds * rate, 0, 1);
    return size(next - to) < 0.002f ? to : next;
}

// Runs a little too far and comes back, like something with weight.
void swing(float& at, float& v, float to, float seconds) {
    constexpr float stiff = 520, damp = 33;
    for (int i = 0; i < 4; i++) {
        const float t = seconds / 4;
        v += ((to - at) * stiff - v * damp) * t;
        at += v * t;
    }
    if (size(to - at) < 0.002f && size(v) < 0.05f) at = to, v = 0;
    if (size(to - at) > 40) at = to > at ? to - 40 : to + 40;
}

void typed() {
    char text[40];
    if (!keyboard::take(text, sizeof text)) return;
    const Stop& stop = here();
    const Row* const row = stop.page ? &stop.page->rows[stop.cursor] : nullptr;
    if (!row || row->kind != RowKind::Browse) return;
    setSearch(text);
    View& v = view;
    v.fill(*row->catalog, waySearch, 0);
    if (v.count == 0) return say("Nothing found for", text);
    enter({nullptr, row->catalog, waySearch, 0, 0});
}

}

int countOf(const Stop& s) {
    if (s.page) return s.page->count;
    if (s.way == wayGroups) return s.catalog->groupCount;
    if (s.way == wayMakes) return s.catalog->makeCount;
    return view.count;
}

static const char* plainTitleOf(const Stop& s) {
    if (s.page) return s.page->title;
    switch (s.way) {
    case wayGroup: return tables::pool + s.catalog->groups[s.which];
    case wayMake: return tables::pool + s.catalog->makes[s.which];
    case wayFavourites: return "Favourites";
    case wayRecent: return "Last used";
    case waySearch: return searched();
    case wayGroups: return s.catalog == &vehicles ? "Classes" : "Kinds";
    case wayMakes: return "Makes";
    default: return s.catalog->title;
    }
}

const char* titleOf(const Stop& s) { return tr(plainTitleOf(s)); }

void see(const Stop& s, int i, Seen& o) {
    o = {};
    o.isReady = true;
    Text name(o.name), value(o.value), hint(o.hint);
    if (s.page) {
        const Row& row = s.page->rows[i];
        name << tr(row.name);
        if (const Quick* const q = quickOf(*s.page, row)) hint << tr(q->name) << ". ";
        hint << tr(row.fitsNow() ? row.hint : row.why);
        o.canBeQuick = canBeQuick(row);
        if (row.kind == RowKind::Line) row.tell(row.which, name), hint << o.name;
        else {
            char plain[sizeof o.value];
            Text text(plain);
            row.value(text), value << tr(plain);
        }
        o.icon = row.icon, o.kind = row.kind, o.isReady = row.isReady();
        o.isOn = row.kind == RowKind::Switch && *row.number;
        if (row.kind == RowKind::Dial) o.part = clamp(static_cast<float>(*row.number - row.low) / static_cast<float>(row.high - row.low), 0, 1);
        if (row.kind == RowKind::Browse && row.which <= wayRecent)
            value << (row.which == wayGroups ? row.catalog->groupCount : row.which == wayMakes ? row.catalog->makeCount : countOf(*row.catalog, static_cast<Way>(row.which), 0));
        return;
    }
    const Catalog& c = *s.catalog;
    o.icon = c.icon;
    if (!isEntries(s)) {
        o.kind = RowKind::Folder;
        const bool isGroups = s.way == wayGroups;
        name << tr(tables::pool + (isGroups ? c.groups : c.makes)[i]);
        value << countOf(c, isGroups ? wayGroup : wayMake, i);
        return;
    }
    if (i >= view.count) return;
    const int row = view.row[i];
    o.kind = RowKind::Act, o.isList = true;
    name << c.name(row), value << tr(c.second(row)), hint << tr(c.verb);
    o.isStarred = isFavourite(c, row);
    o.picture = option::of(option::pictures_) ? c.rows[row].picture : 0;
    o.isSquare = &c == &weapons && c.rows[row].make == 1;
}

void say(const char* what, const char* value) {
    Text(said) << tr(what);
    Text(saidValue) << tr(value);
    saidAt = nowMs(), saidFor = answerTime;
}
void sayLonger(const char* what, const char* value) { say(what, value), saidFor = 7; }
void say(const char* what, int64_t number, const char* unit) {
    char value[48];
    Text(value) << number << tr(unit);
    say(what, value);
}

void showScore(const char* name, const char* value, bool isBig) {
    if (scoreCount == size(scores) || !option::of(option::scores)) return;
    Score& s = scores[scoreCount++];
    s.name = tr(name), s.isBig = isBig;
    Text(s.value) << tr(value);
}
void showScore(const char* name, float value, const char* unit, bool isBig) {
    char text[24];
    Text out(text);
    *unit ? out.tenths(value) << unit : out << static_cast<int>(value + 0.5f);
    showScore(name, text, isBig);
}

static Score party;
static uint64_t partyUntil;
void celebrate(const char* name, float value, const char* unit) {
    party.name = name;
    Text out(party.value);
    unit[0] == ' ' && unit[1] == 'm' ? out.tenths(value) << unit : out << static_cast<int>(value + 0.5f) << tr(unit);
    partyUntil = nowMs() + 2200;
}

bool isQuickThere(int number) { return rowOf(number, tabs) != nullptr; }
void clearQuick(int which) {
    const Saving saving;
    option::of(quicks[which].option) = 0;
    say(quicks[which].name, "free");
}
void tellQuick(int which, Text& out) {
    const int number = option::of(quicks[which].option);
    const Row* const row = number ? rowOf(number, tabs) : nullptr;
    out << (row ? tr(row->name) : "free");
}

bool sure(const char* what, const char* ask, int which) {
    constexpr uint64_t patience = 4000;
    static const char* asked;
    static int askedFor;
    static uint64_t since;
    const uint64_t now = nowMs();
    if (asked == what && askedFor == which && now - since < patience) return asked = nullptr, true;
    asked = what, askedFor = which, since = now;
    say(what, ask), saidFor = 4;
    return false;
}

bool menu::isOpen() { return opened; }

void menu::wait() {
    pad::keepFromGame(0);
    pad::takePressed();
    lastMs = nowMs();
}

void menu::frame(Sheet& sheet) {
    const uint64_t now = nowMs();
    if (!startMs) startMs = now, option::setUp(), tellNews();
    const float seconds = clamp(static_cast<float>(now - lastMs) / 1000, 0, 0.05f);
    lastMs = now;
    keyboard::frame();
    typed();
    handle(now);
    openness = opened ? approach(openness, 1, seconds, 15) : approach(openness, 0, seconds, 22);
    swing(glide, speed, static_cast<float>(here().cursor), seconds);
    turning = approach(turning, 1, seconds, 11);
    punch = approach(punch, 0, seconds, 9);
    const float age = static_cast<float>(now - saidAt) / 1000;
    const bool speaks = saidAt && age < saidFor;
    const float hold = inSince ? clamp((static_cast<float>(now - inSince) - 180) / static_cast<float>(longPress - 180), 0, 1) : 0;
    const Scene scene = {path, depth, countOf(here()), openness, glide, speed, turning, direction, punch, hold, isEditing, isUsual(), keyboard::isOpen(),
                         static_cast<float>((now - startMs) % 3600000) / 1000, speaks ? said : nullptr, saidValue, age, saidFor, scores, scoreCount};
    // With "Keep my switches", what was changed is written down when the menu closes.
    static bool wasOpen;
    if (wasOpen && !opened && option::of(option::keepOn)) option::save();
    wasOpen = opened;
    if (openness > 0 || speaks) {
        const int look = option::of(option::layout);
        look == option::classic ? paintClassic(scene, sheet) : look == option::list ? paintStack(scene, sheet) : paintDeck(scene, sheet);
    }
    if (now < partyUntil) showScore(party.name, party.value, true);
    const Scene scored = {scene.path, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, false, false, scene.time, nullptr, nullptr, 0, 0, scores, scoreCount};
    if (scoreCount) paintScores(scored, sheet);
    scoreCount = 0;
}

}
