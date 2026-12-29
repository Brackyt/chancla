#include "make.h"
#include "menu.h"
#include "tables.h"
#include "world.h"

namespace chancla {

int world::people = 100, world::traffic = 100, world::calm, world::panic, world::noPolice;

namespace {

using namespace world;

int peopleLimit;
float carFactor;
bool hasLimit, hasFactor, wasPolice;
bool isClearing;
uint64_t clearSince;

// Everybody runs: each one around the player is told once, a few in each frame. The game's own call for everybody at once
// does nothing when it is the only one.
class Panic {
public:
    void frame(const Now& n) {
        if (!isOn_) isOn_ = true, isTold_ = false, asked_ = ran_ = 0, since_ = 0;
        native(Fact::AllFleeNow, n.player);
        look(n);
        if (n.ms < next_) return;
        next_ = n.ms + 100;
        constexpr int atOnce = 3;
        static Near close[atOnce];
        const int found = nearest(Kind::Person, n.place, reach, close, atOnce, [&](Thing t) { return t != n.body && t.isStreet() && t.isOut() && !isIn(t.id()) && !isPolice(t.model()); });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(close[i].thing);
            if (!h || native<bool>(Fact::IsDead, h, true)) continue;
            // Who sits in a vehicle beside the driver goes where the driver goes.
            const Handle car = native<Handle>(Fact::CarOf, h, false);
            const bool isPassenger = car && native<Handle>(Fact::CarSeat, car, -1) != h;
            add({h, close[i].thing.id(), n.ms, 0, isPassenger});
            if (!isPassenger) run(h, n);
        }
    }
    // They calm down again, a few in each frame.
    bool end() {
        isOn_ = false;
        for (int i = 0; i < 4 && count_ > 0; i++) {
            const Scared s = list_[--count_];
            if (!s.isDone && exists(s.who)) native(Fact::TasksStop, s.who, 0, 0, 1, 1, 0);
        }
        return count_ == 0;
    }
    bool isOn() const { return isOn_ || count_ > 0; }

private:
    static constexpr float reach = 45;
    struct Scared {
        Handle who;
        uint32_t id;
        uint64_t since;
        int tries;
        bool isDone; // nothing to ask any more
    };

    static bool isPolice(uint64_t model) {
        static int group = -1;
        for (int i = 0; group < 0 && i < size(tables::peopleGroups); i++)
            if (isSame(tables::pool + tables::peopleGroups[i], "Police and services")) group = i;
        for (const auto& row : tables::peopleRows)
            if (row.key == model) return row.group == group;
        return false;
    }
    static bool isSame(const char* a, const char* b) {
        while (*a && *a == *b) a++, b++;
        return *a == *b;
    }
    bool isIn(uint32_t id) const {
        for (int i = 0; i < count_; i++)
            if (list_[i].id == id) return true;
        return false;
    }
    void add(const Scared& s) {
        if (count_ == size(list_)) list_[0] = list_[--count_];
        list_[count_++] = s;
    }
    void run(Handle h, const Now& n) {
        native(Fact::Flee, h, n.player, 0, 0);
        if (!since_) since_ = n.ms;
        asked_++;
    }
    // Whether they really do it. Who does not is told once more.
    void look(const Now& n) {
        for (int i = 0, looks = 0; i < count_ && looks < 3; i++) {
            Scared& s = list_[i];
            if (n.ms - s.since < 1200) continue;
            if (!exists(s.who) || (placeOf(s.who) - n.place).size() > 2 * reach) {
                list_[i--] = list_[--count_], looks++;
                continue;
            }
            s.since = n.ms, looks++;
            if (s.isDone) continue;
            if (native<bool>(Fact::IsFleeing, s.who)) {
                if (s.tries >= 0) s.tries = -1, ran_++;
            } else if (s.tries == 0) {
                s.tries = 1, run(s.who, n);
            }
        }
        if (isTold_ || !since_ || n.ms - since_ < 5000) return;
        isTold_ = true;
        report("everybody runs: told ", "", asked_), report("everybody runs: did ", "", ran_);
        if (ran_ == 0 && asked_ >= 3) problem("W1", "Everybody runs", "nobody nearby starts to run");
    }

    bool isOn_ = false, isTold_ = false;
    Scared list_[64] = {};
    int count_ = 0, asked_ = 0, ran_ = 0;
    uint64_t next_ = 0, since_ = 0;
};
constinit Panic fear = {};

bool isOn() { return fear.isOn() || people != 100 || traffic != 100 || calm || panic || noPolice || wasPolice || isClearing || hasLimit || hasFactor; }

// More than usual needs more room than the game allows itself. Its own numbers come back afterwards.
void limits() {
    const uint64_t a = game<uint64_t>(Fact::PeopleLimit), b = isPointer(a) ? at<uint64_t>(a + 0x20) : 0;
    const bool wantsMore = people > 100, wantsCars = traffic > 100;
    if (isPointer(b)) {
        const int now = at<int32_t>(b + 0x5c);
        if (wantsMore && !hasLimit && now >= 50 && now <= 600) peopleLimit = now, hasLimit = true;
        if (hasLimit) putAt<int32_t>(b + 0x5c, wantsMore ? least(480, peopleLimit * people / 100) : peopleLimit);
        if (!wantsMore) hasLimit = false;
    }
    if (known(Fact::CarFactor)) {
        const float now = game<float>(Fact::CarFactor);
        if (wantsCars && !hasFactor && now > 0.05f && now < 5) carFactor = now, hasFactor = true;
        if (hasFactor) gameSet<float>(Fact::CarFactor, wantsCars ? least(3.0f, carFactor * static_cast<float>(traffic) / 100) : carFactor);
        if (!wantsCars) hasFactor = false;
    }
}

void clearSome(const Now& n) {
    constexpr int atOnce = 4;
    static Near cars[atOnce + 1];
    const int count = nearest(Kind::Car, n.place, 90, cars, atOnce, [&](Thing t) { return t.isStreet() && t != n.carThing; });
    for (int i = 0; i < count; i++) remove(handleOf(cars[i].thing));
    if (count == 0 || n.ms - clearSince > 5000) isClearing = false;
}

void frame(const Now& n) {
    limits();
    if (people != 100) {
        const float f = static_cast<float>(people) / 100;
        native(Fact::PeopleNow, f), native(Fact::WalkersNow, f), native(Fact::IdlersNow, least(1.0f, f));
    }
    if (traffic != 100) {
        const float f = static_cast<float>(traffic) / 100;
        native(Fact::CarsNow, f), native(Fact::RandomCarsNow, f), native(Fact::ParkedCarsNow, f);
    }
    if (calm) native(Fact::NoAlarmNow), native(Fact::NoAngerNow);
    panic ? fear.frame(n) : void(fear.end());
    if (noPolice || wasPolice) native(Fact::Patrols, noPolice == 0), wasPolice = noPolice;
    if (isClearing) clearSome(n);
}

bool stop() {
    people = traffic = 100, calm = panic = noPolice = 0, isClearing = false;
    limits();
    if (wasPolice) native(Fact::Patrols, true);
    wasPolice = false;
    return fear.end();
}

}

const Power streetPower = {"Street", isOn, frame, stop};

void world::clearStreet() { isClearing = true, clearSince = nowMs(), say("Street", "making room"); }
void world::callCrowd() { native(Fact::PeopleFill), say("People", "coming"); }

}
