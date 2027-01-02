// Rapid fire. How long a gun waits after a shot is no number of the gun itself: every class of guns has a table with the times of
// its moves, and the wait is one of them, with others for single guns behind it. The gun in the hand leads to its table.
// A gun that fires once for each pull gets its pulls too: while R2 is held, the finger is lifted for it after each shot.
#include "menu.h"
#include "parts.h"
#include "player.h"

namespace chancla {

int player::rapid;
constexpr const char* const player::rapidNames[] = {"Off", "Twice as fast", "Three times", "Five times"};

namespace {

using player::rapid;
constexpr const char* name = "Rapid fire";

// The gun in the right hand, the way the game itself goes there.
uint64_t gunOf(const Now& n) {
    const Calling calling(Fact::PersonHands);
    const uint64_t hands = routine<uint64_t(uint32_t)>(Fact::PersonHands)(n.body.id()), held = isPointer(hands) ? at<uint64_t>(hands + 0x90) : 0;
    const uint64_t all = game<uint64_t>(Fact::HeldThings);
    if (!isPointer(held) || !isPointer(all)) return 0;
    constexpr uint32_t slotBits = 0x1ffff, turnBits = 0x7fe0000;
    const uint32_t id = at<uint32_t>(held + 0x18), slot = id & slotBits, whole = at<uint32_t>(all + 0x28);
    const uint64_t things = at<uint64_t>(all), marks = at<uint64_t>(all + 0x20);
    if (slot >= at<uint32_t>(all + 0xc) || !isPointer(things) || !isPointer(marks)) return 0;
    const uint32_t mark = at<uint32_t>(marks + 4ull * slot);
    if ((mark & whole) != whole || (mark & turnBits) != (id & ~slotBits)) return 0; // it is gone
    const Thing thing(things + static_cast<uint64_t>(slot) * at<uint32_t>(all + 8));
    const uint64_t part = routine<uint64_t(uint32_t)>(Fact::ThingGun)(thing.id()), gun = isPointer(part) ? at<uint64_t>(part + 0x1f08) : 0;
    return isPointer(gun) ? gun : 0;
}
uint64_t waitOf(uint64_t gun) {
    constexpr uint32_t fromShotToShot = 0x297a5e32;
    const uint64_t moves = at<uint64_t>(gun + 0x770), table = isPointer(moves) ? at<uint64_t>(moves + 0x58) : 0;
    if (!isPointer(table)) return 0;
    const Calling calling(Fact::MoveTime);
    const uint64_t wait = routine<uint64_t(uint64_t, uint32_t)>(Fact::MoveTime)(table, fromShotToShot);
    return isPointer(wait) ? wait : 0;
}

class Waits {
public:
    void frame(const Now& n) {
        if (rapid != by_) giveBack(), by_ = rapid, next_ = 0, told_ = 0;
        if (!by_ || n.ms < next_) return;
        next_ = n.ms + 150, gun_ = gunOf(n);
        if (!gun_) return;
        const uint64_t wait = waitOf(gun_), usual = wait ? at<uint64_t>(wait + 8) : 0, others = wait ? at<uint64_t>(wait + 0x18) : 0;
        const uint32_t count = isPointer(others) ? least(at<uint32_t>(wait + 0x14), 16u) : 0;
        const Wait* const first = shorten(usual);
        for (uint32_t i = 0; i < count; i++) shorten(at<uint64_t>(others + 8ull * i));
        if (told_ == gun_) return;
        const bool isFirst = !told_;
        told_ = gun_;
        if (!first) {
            report("rapid fire: no time between its shots: ", !wait ? "no table" : !usual ? "no usual one" : "not a time");
            if (isFirst) say(name, "not with this weapon");
            return;
        }
        char room[40];
        Text t(room);
        t << static_cast<int>(first->was * 1000 + 0.5f) << " > " << static_cast<int>(first->now * 1000 + 0.5f) << " ms";
        report("rapid fire: from shot to shot ", t.c_str(), count);
        if (isFirst) say(name, t.c_str());
    }
    void giveBack() {
        for (int i = 0; i < count_; i++) {
            const Wait& w = waits_[i];
            if (at<uint32_t>(w.place - 4) == w.mark && at<float>(w.place) == w.now) putAt(w.place, w.was); // only where the same thing still is
        }
        count_ = 0, gun_ = 0;
    }
    bool isOn() const { return count_ > 0; }
    bool hasGun() const { return gun_ != 0; }

private:
    struct Wait {
        uint64_t place;
        uint32_t mark;
        float was, now;
    };
    const Wait* shorten(uint64_t entry) {
        if (!isPointer(entry)) return nullptr;
        const uint64_t place = entry + 4;
        const float is = at<float>(place);
        int i = 0;
        while (i < count_ && waits_[i].place != place) i++;
        if (i < count_ && is == waits_[i].now) return &waits_[i];
        if (!(is > 0.01f && is < 5) || i == size(waits_)) return nullptr; // that is something else
        constexpr float parts[] = {1, 1 / 2.0f, 1 / 3.0f, 1 / 5.0f};
        waits_[i] = {place, at<uint32_t>(entry), is, most(is * parts[by_], 0.01f)};
        count_ = most(count_, i + 1);
        putAt(place, waits_[i].now);
        return &waits_[i];
    }
    Wait waits_[128] = {};
    int count_ = 0, by_ = 0;
    uint64_t next_ = 0, gun_ = 0, told_ = 0;
};
constinit Waits waits = {};

// After the first shot of a pull. A gun that goes on by itself never waits long enough for this.
class Finger {
public:
    void frame(const Now& n) {
        const bool pulls = rapid && waits.hasGun() && !n.car && !n.isDead && !menu::isOpen() && (pad::held() & ~pad::kept() & button::r2);
        if (!pulls) return rest();
        if (native<bool>(Fact::IsShooting, n.player)) shotAt_ = n.ms;
        constexpr uint64_t up = 40, patience = 80, reload = 6000;
        if (isUp_ ? n.ms - since_ < up : !shotAt_ || n.ms - shotAt_ < patience || n.ms - since_ < patience || n.ms - shotAt_ > reload) return;
        isUp_ = !isUp_, since_ = n.ms;
        pad::liftForGame(isUp_ ? button::r2 : 0);
    }
    void rest() {
        if (isUp_) pad::liftForGame(0);
        isUp_ = false, shotAt_ = 0;
    }
    bool isUp() const { return isUp_; }

private:
    uint64_t shotAt_ = 0, since_ = 0;
    bool isUp_ = false;
};
constinit Finger finger = {};

}

const Power rapidPower = {name, [] { return rapid || waits.isOn() || finger.isUp(); }, [](const Now& n) { waits.frame(n), finger.frame(n); }, [] { return rapid = 0, finger.rest(), waits.giveBack(), true; }};

}
