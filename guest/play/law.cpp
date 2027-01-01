// Stars and the police. What is known about the calls:
//   - the game keeps a score, and the stars follow it. `wanted_set` only ever raises. To get to a lower number, everything
//     has to be cleared first.
//   - it does not go above the highest number that the game allows at that moment, so that one comes first.
//   - the police come for a crime they know about. After stars out of nowhere they have to be told where the player is, again
//     and again, or they lose interest. The first ones took 16 to 36 seconds.
//   - six stars need a higher score than the game allows itself, so that comes before everything else, again each second. The
//     game sends nobody new at six: see sixth.cpp.
#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

int player::neverWanted, player::stars, player::holdStars;

namespace {

using namespace player;

constexpr int usualMost = 5, usualScore = 17010, scoreForSix = 20000;

bool canSix() { return known(Fact::ScoreMost); }

// The game may give six stars only while they are wanted.
class Six {
public:
    void allow(uint64_t now) {
        if (!canSix() || (isOn_ && now < next_)) return;
        isOn_ = true, next_ = now + 1000;
        openSixth();
        native(Fact::ScoreMost, scoreForSix);
        if (native<int>(Fact::WantedMost) < 6) native(Fact::WantedLimit, 6);
    }
    void end() {
        if (!isOn_) return;
        isOn_ = false;
        closeSixth();
        native(Fact::WantedLimit, usualMost), native(Fact::ScoreMost, usualScore);
    }
    bool isOn() const { return isOn_; }

private:
    bool isOn_ = false;
    uint64_t next_ = 0;
};
constinit Six six = {};

int level(Handle me) { return native<int>(Fact::WantedLevel, me); }
bool isAfter(Handle me) { return level(me) > 0 || native<bool>(Fact::LawActive, me, 0, true); } // the level is 0 in some chases

// Everything that a chase consists of, all in the same frame.
void clearAll(Handle me) {
    native(Fact::ChaseEnd, me, 0x11ca4541, 0, 0);
    native(Fact::CrimesForget, me);
    native(Fact::WantedClear, me);
    native(Fact::PoliceClear, me, 0);
    native(Fact::WantedSet, me, 0);
}

// Never wanted: whatever there is goes at once, and the game may not give any more.
class Never {
public:
    void frame(const Now& n) {
        if (!isOn_) {
            isOn_ = true, since_ = n.ms, isTold_ = false;
            const int before = native<int>(Fact::WantedMost);
            most_before_ = before > 0 && before < 6 ? before : usualMost;
            report("stars: never, there were ", "", level(n.player));
        }
        if (who_ && who_ != n.player && exists(who_)) native(Fact::WantedOff, who_, false);
        who_ = n.player;
        native(Fact::WantedLimit, 0);
        native(Fact::WantedOff, n.player, true);
        if (!isAfter(n.player)) {
            since_ = n.ms, isTold_ = false;
            return;
        }
        clearAll(n.player);
        if (n.ms - since_ > 3000 && !isTold_) isTold_ = true, problem("S4", "Never wanted", level(n.player) > 0 ? "stars do not go away" : "the search goes on");
    }
    void end() {
        if (!isOn_) return;
        isOn_ = false;
        if (exists(who_)) native(Fact::WantedOff, who_, false);
        native(Fact::WantedLimit, most_before_);
        who_ = {};
    }
    bool isOn() const { return isOn_; }

private:
    bool isOn_ = false, isTold_ = false;
    int most_before_ = usualMost;
    Handle who_;
    uint64_t since_ = 0;
};

// Stars from the menu: exactly that many, with police.
class Asked {
public:
    void ask(uint64_t now) { step_ = Step::Settle, since_ = now; }
    bool isBusy() const { return step_ != Step::Idle; }
    bool isCalling() const { return calls_; }
    void forget() { step_ = Step::Idle, calls_ = false; }

    void frame(const Now& n) {
        const uint64_t age = n.ms - since_;
        const Handle me = n.player;
        switch (step_) {
        case Step::Idle: break;
        case Step::Settle: // until the dial stands still
            if (age < 350) break;
            tries_ = 0;
            give(n);
            break;
        case Step::Look:
            if (age < 900) break;
            if (level(me) == stars) return arrived(n);
            if (++tries_ < 3) return give(n);
            tell(n);
            step_ = Step::Idle;
            break;
        }
        if (calls_) call(n);
    }

private:
    enum class Step { Idle, Settle, Look };

    void give(const Now& n) {
        const Handle me = n.player;
        const int now = level(me);
        native(Fact::WantedOff, me, false);
        if (stars < now || stars == 0 || tries_ > 0) clearAll(me);
        if (stars <= usualMost) six.end();
        if (stars > 0) {
            if (stars > usualMost) six.allow(n.ms);
            else if (native<int>(Fact::WantedMost) < stars) native(Fact::WantedLimit, usualMost);
            native(Fact::WantedSet, me, stars);
        }
        report("stars: asked for ", "", stars), report("stars: there were ", "", now);
        step_ = Step::Look, since_ = n.ms;
    }

    void arrived(const Now& n) {
        step_ = Step::Idle;
        report("stars: now ", "", stars);
        if (stars == 0) return calls_ = false, say("Wanted level", "all gone");
        calls_ = true, callsSince_ = n.ms, nextCall_ = 0;
        if (stars > usualMost && !openSixth()) return say("Wanted level", "6 stars. The game sends no police at 6");
        say("Wanted level", static_cast<int64_t>(stars), stars == 1 ? " star. The police are on the way" : " stars. The police are on the way");
    }

    void tell(const Now& n) {
        const int now = level(n.player);
        if (native<bool>(Fact::WantedIsOff, n.player)) return problem("S1", "Wanted level", "the story allows none right now");
        if (now == 0) return problem("S2", "Wanted level", "the game gave none. Try at another place");
        char text[48];
        Text(text) << "asked " << stars << ", the game gave " << now;
        problem("S3", "Wanted level", text);
        calls_ = now > 0, callsSince_ = n.ms;
    }

    // The police hear where the player is, for the first minute, or for as long as the stars are kept.
    void call(const Now& n) {
        constexpr uint64_t every = 1000, forHowLong = 60000;
        if (n.ms < nextCall_) return;
        nextCall_ = n.ms + every;
        if (level(n.player) == 0 || (!holdStars && n.ms - callsSince_ > forHowLong)) return void(calls_ = false);
        native(Fact::PoliceSaw, n.player, 0);
    }

    Step step_ = Step::Idle;
    uint64_t since_ = 0, callsSince_ = 0, nextCall_ = 0;
    int tries_ = 0;
    bool calls_ = false;
};

constinit Never never = {};
constinit Asked wish_ = {};
uint64_t again;

bool isOn() { return six.isOn() || neverWanted || never.isOn() || wish_.isBusy() || wish_.isCalling() || holdStars; }

void frame(const Now& n) {
    if (neverWanted) return wish_.forget(), six.end(), stars = 0, never.frame(n);
    never.end();
    wish_.frame(n);
    // For as long as there are six. When they are over, for whatever reason, the game has its own limits back.
    if (six.isOn() && !wish_.isBusy()) level(n.player) == 6 || (holdStars && stars == 6) ? six.allow(n.ms) : six.end();
    if (six.isOn()) holdSixth(n);
    if (!holdStars || stars == 0 || wish_.isBusy() || n.ms < again) return;
    again = n.ms + 1000;
    if (level(n.player) < stars) wish_.ask(n.ms);
}

}

const Power pardonPower = {"Wanted level", isOn, frame, [] {
                               neverWanted = holdStars = stars = 0;
                               wish_.forget(), never.end(), six.end();
                               return true;
                           }};

// Other rows that would keep the police away do not go together with stars, so the newer wish wins.
void player::starsChanged() {
    if (stars > 0) neverWanted = 0, ignoredByAll = 0, world::noPolice = 0;
    if (neverWanted && stars == 0) return;
    wish_.ask(nowMs());
}

// The dial shows what the game has, unless the player is just turning it.
void player::watchStars(const Now& n) {
    static uint64_t next;
    if (n.ms < next || neverWanted || holdStars || wish_.isBusy()) return;
    next = n.ms + 400;
    stars = most(0, least(level(n.player), 6));
}

}
