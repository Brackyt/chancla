// Between the menu and how it looks. A look is one function that gets a Scene and fills a Sheet. It knows nothing of the
// game, and the menu knows nothing of colours.
#pragma once
#include "catalog.h"
#include "maths.h"

namespace chancla {

struct Stop {
    const Page* page;       // one of the two. None: what the search over the whole menu found
    const Catalog* catalog;
    Way way;
    int which;
    int cursor;
};

int countOf(const Stop& stop);
const char* titleOf(const Stop& stop);
void see(const Stop& stop, int index, Seen& out);

struct Scene {
    const Stop* path; // from the tabs to where we are
    int depth;
    int count;       // rows here
    float open;      // 0 closed, 1 open, and on the way in between
    float glide;     // where the light is, in rows: runs after the cursor
    float speed;     // rows per second, for things that lean when they move
    float turn;      // from 0 to 1 after another page came
    int direction;   // 1 for a page further in, -1 for one back
    float punch;     // from 1 to 0 after something was done
    float hold;      // 0 to 1 while the button for a favourite is held
    bool isEditing;  // left and right change the value
    bool isUsual;    // Cross selects and Circle goes back, not only the D-pad
    bool isTyping;   // the keyboard is on the screen
    float time;      // in seconds, for things that never stand still
    const char* said; // the last answer, nullptr when it is over
    const char* saidValue;
    float saidAge;   // in seconds
    float saidFor;
    const Score* score;
    int scores;
    bool onBar = false; // the search bar is chosen, and none of the rows

    const Stop& here() const { return path[depth]; }
};

struct Theme {
    uint32_t from, to, ink; // the two ends of the bright colour, and what is written on it
};
const Theme& theme();

void paintDeck(const Scene& scene, Sheet& sheet);  // cards at the lower edge
void paintStack(const Scene& scene, Sheet& sheet); // List: such cards below each other
void paintPanel(const Scene& scene, Sheet& sheet); // the one that comes first: a calm panel at the side
void paintScores(const Scene& scene, Sheet& sheet); // also without the menu
struct WheelScene {
    float open; // 0 to 1
    int chosen; // -1: none
    const Seen* place; // all of them, from the top and to the right. Without a name: free
};
void paintWheel(const WheelScene& wheel, Sheet& sheet);
// In capitals, and in the language of the menu.
template <uint32_t n> void shout(char (&out)[n], const char* text) {
    Text t(out);
    bool isAccent = false; // the small ones of these are 0x20 above the large ones
    for (text = tr(text); *text; text++) {
        const auto c = static_cast<uint8_t>(*text);
        t << (isAccent && c >= 0xa0 && c != 0xb7 && c != 0xbf ? static_cast<char>(c - 0x20) : upper(*text));
        isAccent = c == 0xc3;
    }
}

// The one thing that comes by itself: that there is a newer version.
enum class PopupKind : uint8_t { None, Ask, Getting, Starting, Failed };
struct PopupScene {
    PopupKind kind;
    float open, hold, part; // each from 0 to 1. hold: of the button that says yes
    const char *ours, *newer;
    const char* where; // what happens to the file that the player starts
    const char *code, *why; // of Failed
};
void paintPopup(const PopupScene& popup, Sheet& sheet);
inline constexpr const char* const barText = "Search the whole menu";
inline constexpr const char* const barHint = "Type what you look for: a switch, a car, a person, a place";

// How long an answer stays, in seconds.
inline constexpr float answerTime = 2.6f;

}
