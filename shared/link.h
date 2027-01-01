// The one block of memory that the loader and our code in the game both see. The loader fills the upper half before
// anything runs; after that each field has one writer.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "facts.h"
#include "saved.h"

namespace chancla {

// How far our code in the game may go. The loader raises it one by one, each time after it saw the one before working.
enum class Stage : uint32_t {
    Pulse = 1, // counts frames
    Paint,     // makes its objects in the HUD and shows a small mark
    Pad,       // reads the controller, takes nothing
    Menu,      // everything
};

enum HookId : uint32_t { hookFrame, hookRender, hookPad, hookScript, hookLaw, hookCount };

struct HookCell {
    uint64_t original; // the game's own routine
    uint64_t calls;
    int64_t inside; // threads that are in our entry right now
};

enum class Wish : uint32_t {
    Run,
    Leave, // undo everything in the game, then say so in `left`
    Sleep, // only pass calls on
};

// What the loader knows about a newer Chancla. It writes this, the menu shows it.
enum class Update : uint32_t {
    Unknown,  // not looked yet, or there was no answer
    Looking,
    Newest,   // there is nothing newer
    Found,
    Getting,
    Starting, // the new one was started, and will ask this one to leave
    Failed,   // and this one stays
};
// Where the file is that was started, as an update has to change it there too.
enum class Origin : uint32_t {
    Unknown,
    Manager, // PS5 Payload Manager keeps it, and can put the new one in its place
    Folder,  // of this console or a drive, where another program took it from
    Device,  // sent from a computer or a phone
};
enum class UpdateWish : uint32_t { None, Look, Get }; // by the menu, and the loader takes it away
enum class Trouble : uint32_t {
    None,
    NoNetwork, // no answer at all
    NotSafe,   // the certificate of who answered is not good
    Clock,     // the same, but only because of the date
    Refused,   // an answer, and not the one that was asked for
    Cut,       // it broke off, or took too long
    List,      // the list of versions makes no sense
    Damaged,   // not the file that was released
    NoLoader,  // nobody on this console takes the file
    NotStarted,
    NotStored, // in the place that the file came from. Nothing else is wrong then
};

struct LogLine {
    uint32_t number; // 1 + its place in the log, written last
    char text[124];
};

// Something that we changed in the game, so that also a later loader can put it back.
struct Planted {
    uint64_t at;             // aligned to 8
    uint64_t original, ours; // all 8 bytes there
    uint32_t hook, isIn;
};

struct Link {
    static constexpr uint64_t goodMagic = 0x31414c434e414843; // CHANCLA1
    static constexpr uint32_t lineCount = 64;

    uint64_t magic;
    uint32_t bytes; // sizeof(Link), so that both sides were built together
    Stage stage;    // by the loader
    static constexpr uint32_t firstHooks = 4; // builds up to 1.1.0 have only these, and a later loader has to find them in the same place
    HookCell hooks[firstHooks]; // entry.S counts on this place
    Planted planted[firstHooks];
    uint64_t wish;        // Wish, by the loader. 8 bytes, so that another loader can write it from outside
    uint32_t left;        // by the game's side: one bit for each HookId
    uint32_t askedLeave;  // by the menu
    uint32_t plantedBits; // by the loader: which hooks there are
    HookCell lawHook;     // entry.S counts on this place
    Planted lawPlanted;   // only when plantedBits says so

    uint64_t live[factCount]; // addresses in this running game, 0 for unknown
    uint64_t codeStart, codeEnd;
    uint64_t cyclesPerMs;
    uint64_t clock; // address of a counter of milliseconds to use instead, for the simulated game. 0 on a console
    char version[16], build[16];
    uint32_t isTried; // somebody ran the menu on a real console with this version of the game

    uint64_t frames;  // that our code saw
    uint64_t renders; // of the HUD, with our things in it
    uint32_t hudFound, hudLost, built;
    uint32_t padReads; // of a controller that is connected
    uint32_t held;     // buttons
    static constexpr uint32_t doingAction = 1000;
    uint32_t doing;    // 1 + the number of the power that has its turn right now, doingAction for a chosen row, 0: none
    uint32_t calling;  // 1 + the Fact of the routine of the game that runs right now, 0: none
    uint64_t actionFrame; // when the last row was chosen
    char action[48];      // and which
    uint64_t worstTick, worstRender; // in cycles
    uint32_t lineNext;
    LogLine lines[lineCount];

    Update update;
    Trouble trouble;       // of Failed
    uint32_t updatePart;   // of Getting, in percent
    char updateVersion[16]; // of the newer one
    UpdateWish updateWish;
    Origin updateOrigin;

    uint32_t savedTurn; // odd while it is being changed, 2 more after each change
    Saved saved;

    HookCell& cell(uint32_t hook) { return hook < firstHooks ? hooks[hook] : lawHook; }
    Planted& plantedFor(uint32_t hook) { return hook < firstHooks ? planted[hook] : lawPlanted; }
};

static_assert(offsetof(Link, hooks) == 16 && offsetof(Link, lawHook) == 264 && sizeof(HookCell) == 24, "entry.S");

// Stands before each of our entries, so that another loader finds this block in the game.
struct Marker {
    static constexpr uint64_t goodMagic = 0x2152455050494c53; // SLIPPER!
    uint64_t magic;
    int64_t toLink; // from the entry behind it
};

}
