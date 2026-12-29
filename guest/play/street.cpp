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

// Everybody runs: each one around the player is told, a few at a time. First with the game's own order to flee. Who does not
// move after that is sent to a place far away instead. What came of it is counted, so that a failure says where it stopped.
class Panic {
public:
    void frame(const Now& n) {
        if (!isOn_) isOn_ = true, isTold_ = false, asked_ = ran_ = sent_ = fled_ = 0, since_ = n.ms;
        look(n);
        if (n.ms < next_) return;
        next_ = n.ms + 100;
        constexpr int atOnce = 3;
        static Near close[atOnce];
        const int found = nearest(Kind::Person, n.place, reach, close, atOnce, [&](Thing t) { return isMeant(t, n) && !isIn(t.id()); });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(close[i].thing);
            if (!h || native<bool>(Fact::IsDead, h, true)) continue;
            // Who sits in a vehicle beside the driver goes where the driver goes.
            const Handle car = native<Handle>(Fact::CarOf, h, false);
            const bool isPassenger = car && native<Handle>(Fact::CarSeat, car, -1) != h;
            add({h, car, close[i].thing.id(), n.ms, 0, isPassenger ? Does::Nothing : Does::Waits, !isPassenger});
            if (isPassenger) continue;
            // Their own ideas would end the order at once.
            native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true);
            native(Fact::Flee, h, n.player, 0, 0), asked_++;
        }
    }
    // They calm down again, a few in each frame.
    bool end() {
        isOn_ = false;
        for (int i = 0; i < 4 && count_ > 0; i++) release(list_[--count_]);
        return count_ == 0;
    }
    bool isOn() const { return isOn_ || count_ > 0; }

private:
    static constexpr float reach = 45;
    enum class Does : uint8_t { Waits, Runs, Nothing }; // Nothing: not told, or both ways failed
    struct Scared {
        Handle who, car;
        uint32_t id;
        uint64_t since;
        int tries;
        Does does;
        bool isTold;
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
    static bool isMeant(Thing t, const Now& n) { return t != n.body && t.isStreet() && t.isOut() && !isPolice(t.model()); }
    bool isIn(uint32_t id) const {
        for (int i = 0; i < count_; i++)
            if (list_[i].id == id) return true;
        return false;
    }
    void add(const Scared& s) {
        if (count_ == size(list_)) release(list_[0]), list_[0] = list_[--count_];
        list_[count_++] = s;
    }
    static void release(const Scared& s) {
        if (!s.isTold || !exists(s.who)) return;
        native(Fact::CalmPerson, s.who, false), native(Fact::KeepTask, s.who, false);
        native(Fact::TasksStop, s.who, 0, 0, 1, 1, 0);
    }
    // Whether they really do it.
    void look(const Now& n) {
        constexpr float isRunning = 1.9f; // m/s, faster than anybody walks
        for (int i = 0, looks = 0; i < count_ && looks < 3; i++) {
            Scared& s = list_[i];
            if (n.ms - s.since < 1500) continue;
            looks++;
            const Vec at = exists(s.who) ? placeOf(s.who) : Vec{};
            if (!exists(s.who) || (at - n.place).size() > 2 * reach) {
                release(s), list_[i--] = list_[--count_];
                continue;
            }
            s.since = n.ms;
            if (s.does != Does::Waits) continue;
            if (s.tries == 0) fled_ += native<bool>(Fact::IsFleeing, s.who);
            if (velocityOf(s.car ? s.car : s.who).flat() > isRunning) {
                s.does = Does::Runs, ran_++;
                continue;
            }
            if (s.car || s.tries++ >= 1) { // a driver has only the first way
                s.does = Does::Nothing;
                continue;
            }
            Vec away = at - n.place;
            away.z = 0;
            native(Fact::TasksStop, s.who, 0, 0, 1, 1, 0);
            native(Fact::GoTo, s.who, at + away.unit() * 60, 3.0f, 0), sent_++;
        }
        if (isTold_ || n.ms - since_ < 7000) return;
        isTold_ = true, tell(n);
    }
    void tell(const Now& n) {
        int near = 0, meant = 0;
        const Things all(Kind::Person);
        for (int i = 0; i < all.slots(); i++) {
            const Thing t = all[i];
            if (!t || t == n.body || (t.place() - n.place).size() > reach) continue;
            near++, meant += isMeant(t, n);
        }
        report("everybody runs: people near ", "", near), report("everybody runs: of the street ", "", meant), report("everybody runs: told ", "", asked_);
        report("everybody runs: flee ", "", fled_), report("everybody runs: sent away ", "", sent_), report("everybody runs: run ", "", ran_);
        char text[40];
        if (asked_ == 0 && near >= 3) Text(text) << near << " near, " << meant << " to tell", problem("W2", "Everybody runs", text);
        if (asked_ >= 3 && ran_ == 0) Text(text) << asked_ << " told, " << fled_ << " flee, 0 run", problem("W1", "Everybody runs", text);
    }

    bool isOn_ = false, isTold_ = false;
    Scared list_[64] = {};
    int count_ = 0, asked_ = 0, ran_ = 0, sent_ = 0, fled_ = 0;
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
