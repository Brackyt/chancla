// One run of the loader, from waiting for the game to leaving it.
#pragma once
#include <functional>
#include <span>

#include "image.h"
#include "inspect.h"
#include "update.h"

namespace chancla {

enum class Outcome {
    AlreadyRunning, // an older one would not go
    NoGame,         // did not start in time
    NoStory,        // did not reach story mode in time
    Refused,        // unknown, hidden, wrong or occupied: nothing was written
    NotPlaced,      // something failed on the way in, and what was done was undone
    StepFailed,     // our code was in, but one of the steps did not work, so it was taken out
    GameClosed,
    Left,           // taken out because somebody asked
    HalfLeft,       // as Left, but not everything could be undone
    HandedOver,     // a newer one that this console has took over, before anything was done
};

#ifndef CHANCLA_BUILD
#define CHANCLA_BUILD "1.2.0 test 14"
#endif
inline constexpr char buildName[] = CHANCLA_BUILD;

class Session {
public:
    Session(Console& console, std::span<const uint8_t> guest) : console_(console), image_(guest), inspector_(console), updater_(console) {}
    Outcome run();

private:
    std::optional<Outcome> waitForGame();
    std::optional<Outcome> waitForStory();
    bool takeOutOld();

    // The ways into the game's memory. Each says why it did not work.
    std::string placeByGame();  // the game itself opens our memory, led there by one of its calls for a moment
    std::string placeByKstuff();
    std::string makeRunnable();
    bool waitForKstuff();
    std::optional<Outcome> place();
    uint64_t freePlace() const;

    bool plant(HookId hook, Fact fact);
    bool unplant();
    bool putBack(int pid, const Planted& p);

    // One after another: asks for it, then looks whether it really happens.
    std::optional<Outcome> climb();
    bool waitFor(const char* step, int patience, const std::function<bool()>& isThere);
    Outcome watch();
    Outcome leave(Outcome good);
    Outcome giveUp(const std::string& why);

    void fillLink();
    void passLog();
    void logNumbers();
    void loadSaved();
    void storeSaved(bool now);
    void keepLast();
    void noteEnd(); // the game closed: was it in the middle of something of ours?
    Link& link() { return *reinterpret_cast<Link*>(memory_.here + image_.linkAt()); }
    bool isAlive() { return console_.isAlive(game_.pid); }
    void say(const std::string& text);
    template <class T> static T get(const T& at) { return __atomic_load_n(&at, __ATOMIC_ACQUIRE); }

    Console& console_;
    Image image_;
    Inspector inspector_;
    Updater updater_;
    Game game_;
    Shared memory_;
    uint64_t there_ = 0; // where the game has it
    std::vector<std::string> last_;
    uint32_t linesPassed_ = 0, savedTurn_ = 0;
    uint64_t savedAt_ = 0;
    std::vector<uint8_t> more_; // what a later build keeps behind our part
};

}
