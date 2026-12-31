// Our turn in each frame of the game: while one of its scripts is at work, on the same thread.
#include "native.h"
#include "parts.h"
#include "powers.h"
#include "sheet.h"

namespace chancla {

namespace {

constinit Door door = {};
uint64_t lastTurn;

uint32_t running() {
    uint32_t number = 0;
    routine<void(uint32_t*)>(Fact::ScriptNumber)(&number);
    return number;
}
// Where the game keeps, for each thread, which script it runs. The simulated game has it behind its clock.
uint64_t threadSlot() {
    if (link().clock) return link().clock + 8;
    uint64_t thread = 0;
#ifdef __x86_64__
    __asm__("movq %%fs:0, %0" : "=r"(thread));
#endif
    return thread - 0x180;
}
// The oldest one that is alive. It goes on for as long as the game does.
uint64_t oldestScript(uint32_t& number) {
    constexpr int listed = 16;
    const uint64_t list = game<uint64_t>(Fact::ScriptList);
    uint64_t best = 0;
    number = UINT32_MAX;
    for (uint64_t i = 0; isPointer(list) && i < listed; i++) {
        const uint64_t script = at<uint64_t>(list + 8 * i);
        if (!isPointer(script) || at<uint64_t>(script) != live(Fact::ScriptClass)) continue;
        const uint32_t n = at<uint32_t>(script + 0x350);
        if (at<uint8_t>(script + 0x34c) == 7 || n == 0 || at<uint64_t>(script + 0x380) == 0 || n >= number) continue;
        best = script, number = n;
    }
    return best;
}

// Cameras, objects and models that no script asked for are forgotten at once, or crash the game. When we come at a
// moment where none is at work, we stand in for one that always runs, until our turn is over.
struct AsScript {
    const SameScript stand{running() == 0};
    bool isGood() const { return stand.isGood() || running() != 0; }
};

void turn(Link& l) {
    static bool toldNone;
    const AsScript script;
    if (!script.isGood()) {
        if (!toldNone) report("pulse: no script is at work, waiting for one");
        toldNone = true;
        return;
    }
    if (wish() == Wish::Leave) {
        constexpr uint32_t both = 1u << hookFrame | 1u << hookScript | 1u << hookLaw;
        if (!(peek(l.left) & both) && powers::stopAll()) __atomic_fetch_or(&l.left, both, __ATOMIC_ACQ_REL);
        return;
    }
    const Stage stage = peek(l.stage);
    if (stage < Stage::Paint) return;
    Sheet& sheet = sheets.blank();
    if (stage < Stage::Menu) {
        sheet.slab(96, 96, 250, 46, 0.2f, {0x0b0b10, 0.75f});
        sheet.words(stage == Stage::Paint ? "CHANCLA  LOADING" : "CHANCLA  CONTROLLER", 96, 107, 250, 21, {0xffffff}, Side::Middle);
    } else {
        powers::frame();
        // The rows ask about the player, so without one the menu has to wait.
        powers::hasBody() ? menu::frame(sheet) : menu::wait();
    }
    sheets.hand();
}

}

SameScript::SameScript(bool isNeeded) {
    if (!isNeeded || !have<Fact::ScriptList, Fact::ScriptClass, Fact::ScriptOwner>()) return;
    uint32_t number;
    const uint64_t script = oldestScript(number);
    if (!script) return;
    slot_ = threadSlot(), before_ = at<uint64_t>(slot_);
    stand_[0] = live(Fact::ScriptOwner), stand_[1] = script;
    putAt(slot_, reinterpret_cast<uint64_t>(stand_));
    if (running() == number) return;
    putAt(slot_, before_), slot_ = 0;
}
SameScript::~SameScript() {
    if (slot_) putAt(slot_, before_);
}

bool isPaused() { return nowMs() - peek(lastTurn) > 300; }

// The game runs its scripts on several threads at once, many in each frame. One of them takes us along.
extern "C" void chancla_after_script() {
    static int lastFrame;
    Link& l = link();
    if (wish() == Wish::Sleep || !door.enter()) return;
    if (const int frame = native<int>(Fact::FrameCount); frame != lastFrame) {
        lastFrame = frame;
        post(lastTurn, nowMs());
        if (__atomic_fetch_add(&l.frames, 1, __ATOMIC_RELAXED) == 0) report("pulse: our code runs in the game");
        const uint64_t start = cycles();
        turn(l);
        const uint64_t took = cycles() - start;
        if (took > l.worstTick) l.worstTick = took;
    }
    door.leave();
}

void detail::call(Fact which, Call& call) {
    const uint64_t address = live(which);
    if (!address) return;
    uint32_t& calling = link().calling;
    const uint32_t before = calling;
    post(calling, static_cast<uint32_t>(which) + 1);
    reinterpret_cast<void (*)(Call*)>(address)(&call);
    post(calling, before);
}

}
