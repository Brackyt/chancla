// The menu as such: pages, rows, lists, where the cursor is. How it looks is not decided here, see look.h.
#pragma once
#include "sheet.h"

namespace chancla {

struct Page;
struct Catalog;

enum class RowKind : uint8_t { Folder, Browse, Switch, Dial, Pick, Spin, Act, Fact, Line };

struct Row {
    const char* name;
    const char* hint = "";
    Icon icon = Icon::Box;
    RowKind kind = RowKind::Act;
    const Page* page = nullptr;             // Folder
    const Catalog* catalog = nullptr;       // Browse
    int* number = nullptr;                  // Switch (0 or 1), Dial, Pick (from 0)
    int low = 0, high = 0, step = 1;        // Dial
    const char* unit = "";                  // Dial
    const char* const* names = nullptr;     // Pick
    int nameCount = 0;                      // Pick
    void (*run)() = nullptr;                // Act, one of the two
    void (*use)(int which) = nullptr;
    void (*spin)(int which, int by) = nullptr; // Spin: a value that is not a plain number
    void (*tell)(int which, Text& out) = nullptr; // Spin, Fact. Pick: what to show instead of the first name
    void (*changed)() = nullptr;            // Switch, Dial, Pick: right after it
    int which = 0;                          // for spin and tell; Browse: what to start with
    bool (*ready)() = nullptr;              // greyed out when it says no: this game version does not have it
    bool (*fits)() = nullptr;               // the same, but only right now, and `why` says what is missing
    const char* why = "";
    const char* onceOn = nullptr;           // Switch: what to do next, said when it goes on
    const char* above = nullptr;            // a heading over it, for the looks that have room. Empty: only a gap

    bool fitsNow() const { return !fits || fits(); }
    bool isReady() const { return (!ready || ready()) && fitsNow(); }
    // The value as a text, such as "On" or "120 %". Nothing for a folder.
    void value(Text& out) const;
    constexpr Row needs(bool (*r)()) const { Row c = *this; c.ready = r; return c; }
    constexpr Row then(void (*f)()) const { Row c = *this; c.changed = f; return c; }
    constexpr Row when(bool (*f)(), const char* why_) const { Row c = *this; c.fits = f, c.why = why_; return c; }
    constexpr Row reads(void (*t)(int, Text&), int w = 0) const { Row c = *this; c.tell = t, c.which = w; return c; }
    constexpr Row under(const char* heading) const { Row c = *this; c.above = heading; return c; }
    constexpr Row told(const char* text) const { Row c = *this; c.onceOn = text; return c; }
};

constexpr Row folder(const char* name, Icon icon, const Page& page, const char* hint = "") { return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Folder, .page = &page}; }
constexpr Row flip(const char* name, Icon icon, int& on, const char* hint = "") { return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Switch, .number = &on}; }
constexpr Row dial(const char* name, Icon icon, int& number, int low, int high, int step, const char* unit, const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Dial, .number = &number, .low = low, .high = high, .step = step, .unit = unit};
}
template <int n> constexpr Row pick(const char* name, Icon icon, int& number, const char* const (&names)[n], const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Pick, .number = &number, .names = names, .nameCount = n};
}
constexpr Row act(const char* name, Icon icon, void (*run)(), const char* hint = "") { return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Act, .run = run}; }
constexpr Row slot(const char* name, Icon icon, void (*use)(int), void (*tell)(int, Text&), int which, const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Act, .use = use, .tell = tell, .which = which};
}
constexpr Row browse(const char* name, Icon icon, const Catalog& catalog, int way, const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Browse, .catalog = &catalog, .which = way};
}
constexpr Row fact(const char* name, Icon icon, void (*tell)(int, Text&), int which = 0, const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Fact, .tell = tell, .which = which};
}
constexpr Row textRow(void (*tell)(int, Text&), int which) { return {.name = "", .icon = Icon::Flag, .kind = RowKind::Line, .tell = tell, .which = which}; }
constexpr Row spin(const char* name, Icon icon, void (*spin)(int, int), void (*tell)(int, Text&), int which = 0, const char* hint = "") {
    return {.name = name, .hint = hint, .icon = icon, .kind = RowKind::Spin, .spin = spin, .tell = tell, .which = which};
}

struct Page {
    const char* title;
    Icon icon;
    const Row* rows;
    int count;
    template <int n> constexpr Page(const char* t, Icon i, const Row (&r)[n]) : title(t), icon(i), rows(r), count(n) {}
};

void quickAction(); // two taps on D-pad Left
// What pressing a kept slot does: bring it back, replace it, empty it. Goes back to the first after one use, and with the page.
extern int slotMode;
// For what cannot be undone: false the first time, and it asks. True when the same is pressed again within a few seconds.
bool sure(const char* what, const char* ask, int which = 0);
// The quick buttons: R1 with an arrow, while the menu is closed, does what a switch or an action does. Holding select on
// such a row puts it on the next free one.
constexpr int quickNumber(const char* page, const char* row) {
    const auto n = static_cast<int>(joaat(row, joaat(page)));
    return n ? n : 1;
}
bool isQuickThere(int number); // whether a row has this number
void clearQuick(int which);
void tellQuick(int which, Text& out);
// The quick wheel: hold the buttons that open the menu, choose with the right stick, let go. After the quick buttons are
// taken, holding select on a row puts it here.
void clearWheel(int place);
void tellWheel(int place, Text& out);
extern int wheelIsOn;
void wheelChanged();
extern const Page tabs; // its rows are the folders of the first level

// What a Browse row starts with.
enum Way : int { wayAll, wayGroups, wayMakes, wayFavourites, wayRecent, waySearch, wayGroup, wayMake };

// Everything that the look has to know about one row or one entry of a list.
struct Seen {
    char name[96], value[64], hint[132];
    Icon icon;
    RowKind kind;
    bool isOn, isReady, isStarred, isList, canBeQuick;
    float part; // 0 to 1, of a dial
    uint64_t picture;
    bool isSquare; // the picture; all others are twice as wide as high
};

// A short answer to what was just done, such as "God mode" and "On".
void say(const char* what, const char* value);
void say(const char* what, int64_t number, const char* unit = "");
void sayLonger(const char* what, const char* value); // long enough to read it out to somebody
void sayNothing(); // the last answer goes away at once
// Something did not work: on the screen with a code that can be read out to somebody, in the log, and on the page "Last
// problems", also after a restart. What each code means: PROBLEMS.md.
void problem(const char* code, const char* what, const char* why);
void tellProblem(int which, Text& out); // 0: the newest
void tellLastLog(int which, Text& out); // of the time before
void tellLog(int which, Text& out);     // of now, 0: the newest
void tellNews();                        // when the game closed by itself the last time

// A newer version of Chancla.
namespace update {
bool isThere();
void look();
void get();
void tell(int, Text& out); // its number, when there is one
void tellNewest(int, Text& out);
void tellPart(int, Text& out);
void tellOrigin(int, Text& out);
void frame();
// The popup: which buttons are its own right now, 0 when there is none. It only comes when `mayCome`.
uint32_t popup(bool mayCome, uint32_t fresh, uint32_t held, uint64_t now);
void paint(Sheet& sheet, float seconds);
}

// Numbers of the toys, such as how far a car flew. Set again in each frame in which they are to be seen.
struct Score {
    const char* name;
    char value[24];
    bool isBig;
};
void showScore(const char* name, const char* value, bool isBig = false);
void showScore(const char* name, float value, const char* unit, bool isBig = false);
// One that stays for two seconds, for a moment that deserves it.
void celebrate(const char* name, float value, const char* unit);

// Settings and everything else on the disk: tell the loader that it changed.
class Saving {
public:
    Saving() { __atomic_fetch_add(&link().savedTurn, 1, __ATOMIC_ACQ_REL); }
    ~Saving() { __atomic_fetch_add(&link().savedTurn, 1, __ATOMIC_ACQ_REL); }
    Saving(const Saving&) = delete;
};
namespace option {
// Their places in the file on the disk.
enum : int {
    layout = 0, accent = 1, side = 4, glide, keepOn, spawnInside, spawnReplace, spawnMaxed, spawnColour,
    spawnAir = 12, pictures_, scores, quick, isSetUp, padOnly, opensWith, language, quickUp = 20, quickRight, quickLeft, firstKept = 24
};
enum Layout : int { deck, list, panel };
inline int& of(int which) { return saved().option[which]; }
void setUp(); // what is not on the disk yet gets its usual value, and what was kept comes back
void save();
}

}
