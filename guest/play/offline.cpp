// Story mode only. The versions that we know have no online mode at all, and these two natives always say 0 there. Should
// a game that we are in ever say something else, everything goes off in that same moment and the loader takes us out.
#include "menu.h"
#include "powers.h"

namespace chancla {

namespace {

enum class State { New, Watching, Useless, Over };
State state;
uint64_t next_;

bool isOnline(Handle player) { return native<int>(Fact::BodyIsOnline, player) != 0 || native<int>(Fact::ScriptIsOnline) != 0; }

}

// False once it is over: then no power gets a turn any more.
bool powers::isStory(const Now& n) {
    if (state == State::Over) return false;
    if (state == State::Useless || n.ms < next_) return true;
    next_ = n.ms + 250;
    if (!have<Fact::BodyIsOnline, Fact::ScriptIsOnline>()) return true;
    const bool is = isOnline(n.player);
    if (state == State::New) {
        // We only go in while story mode runs, so a yes at the very start means something else.
        state = is ? State::Useless : State::Watching;
        report(is ? "online: the game says yes in story mode, so this cannot be used" : "online: no, and it is looked at all the time");
        return true;
    }
    if (!is) return true;
    state = State::Over;
    report("online: the game is not in story mode any more, everything goes off");
    say("Story mode only", "the menu takes itself out");
    post(link().askedLeave, 1u);
    return false;
}

}
