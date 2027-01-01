// The getaway driver. Robbers wait at a shop, jump in, and the police come after the vehicle. Whoever shakes them off and brings
// the robbers to their hideout gets a share, and the next job is hotter.
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "jobs.h"
#include "menu.h"
#include "player.h"
#include "toys.h"
#include "wayin.h"
#include "world.h"

namespace chancla {

int toys::getawayHeat;
constexpr const char* const toys::getawayHeats[] = {"More each time", "2 stars", "3 stars", "4 stars", "5 stars"};

namespace {

using namespace toys;

constexpr int mostRobbers = 3, leastHeat = 2, mostHeat = 5;
constexpr uint64_t looks[] = {0x724abb11bf7f968f, 0xbd770653856867a6, 0xc6781efa67d2dae7, 0xe04258f0c2377648, 0xdb2b16ea614df668, 0x2565ff1b35c166f7};
constexpr uint32_t guns[] = {0x362c337e, 0x78f78bad, 0xf238661c};

struct Robber {
    Handle who;
    int mark;
    WayIn way;
    uint64_t next;
};

class Getaway {
public:
    void begin(const Now& n) {
        if (n.inMission) return say("Getaway", "not during a mission");
        if (isTaxi()) taxi(); // one job at a time
        lead_.begin();
        step_ = Step::Looking, next_ = 0, tries_ = done_ = earned_ = 0;
        if (!n.isDriving) say("Getaway", "sit at the wheel of something fast, with free seats");
    }
    void end() {
        if (step_ == Step::Off) return;
        scatter(), lead_.end();
        step_ = Step::Off;
        if (earned_ > 0) celebrate(isRecord(bestHaul, static_cast<float>(earned_)) ? "Best haul ever" : "This haul", static_cast<float>(earned_), " dollars");
    }
    void another(const Now& n) { scatter(), lead_.off(), rest(n, 500), say("Getaway", "looking for another job"); }
    bool isOn() const { return step_ != Step::Off; }
    void tell(Text& out) const { isOn() ? out << '$' << earned_ : out << "start"; }

    void frame(const Now& n) {
        if (n.inMission || n.isDead) return say("Getaway", "over"), end();
        if (n.inScene) return;
        if (count_ && !lookAfter(n)) return lost(n, "nobody is left to pay you");
        switch (step_) {
        case Step::Off: return;
        case Step::Resting:
            if (n.ms > next_) step_ = Step::Looking, tries_ = 0;
            return;
        case Step::Looking: return look(n);
        case Step::ToThem: return toThem(n);
        case Step::GettingIn: return gettingIn(n);
        case Step::Chase: return chase(n);
        case Step::ToHideout: return toHideout(n);
        case Step::GettingOut: return gettingOut(n);
        }
    }

private:
    enum class Step : uint8_t { Off, Resting, Looking, ToThem, GettingIn, Chase, ToHideout, GettingOut };

    void rest(const Now& n, uint64_t ms) { step_ = Step::Resting, next_ = n.ms + ms; }
    void drop(int i) { one_[i] = one_[--count_], one_[count_] = {}; }
    void scatter() {
        maker::cancel(came), coming_ = 0;
        for (; count_; drop(0)) world::unmark(one_[0].mark), jobs::letGo(one_[0].who);
    }
    void lost(const Now& n, const char* why) { say("Getaway", why), scatter(), lead_.off(), done_ = 0, rest(n, 6000); }
    // Whoever is dead or gone is no longer one of them. false: that was the last one.
    bool lookAfter(const Now& n) {
        for (int i = 0; i < count_; i++) {
            if (exists(one_[i].who) && !native<bool>(Fact::IsDead, one_[i].who, true)) continue;
            world::unmark(one_[i].mark), jobs::takeOut(one_[i].who, n), drop(i--);
            if (count_) say("Getaway", "one of them is dead");
        }
        return count_ > 0 || coming_ > 0;
    }

    // ---------------------------------------------------------------- where it is
    // A shop that is not too far away, or else somewhere beside a road.
    void look(const Now& n) {
        showScore("Getaway", "looking");
        if (!n.isDriving || n.ms < next_) return;
        constexpr int shops = 5, patience = 60;
        const char* name = "Robbery";
        Vec place, road;
        if (tries_ < 4) {
            int found = 0, shop = -1;
            for (int i = 0; i < places.count; i++) {
                const Vec at = placeOfRow(i);
                const float far = (at - n.place).flat();
                if (places.rows[i].group != shops || i == last_ || far < 200 || far > 1500) continue;
                if (chance() * static_cast<float>(++found) < 1) shop = i; // each one as likely as the others
            }
            if (shop >= 0 && jobs::roadAt(placeOfRow(shop), road) && (road - placeOfRow(shop)).flat() < 45 && size(road.z - placeOfRow(shop).z) < 8) place = placeOfRow(shop), name = places.name(shop), last_ = shop;
            else return void(tries_++);
        } else {
            const Vec wish = n.place + ahead((chance() * 2 - 1) * pi) * (250 + chance() * 450);
            const bool isRoad = jobs::roadAt(wish, road);
            const float way = (road - n.place).flat();
            if (!isRoad || way < 150 || way > 1200) {
                if (++tries_ > patience) say("Getaway", "no job around here. Drive to where roads are"), rest(n, 8000);
                return;
            }
            place = road + beside(chance() * 2 * pi) * 12;
        }
        // They wait between the road and the door, where a vehicle can get to.
        const Vec d = Vec{place.x - road.x, place.y - road.y, 0};
        wait_ = road + (d.size() > 1 ? d.unit() : beside(0)) * clamp(d.size(), 5, 9);
        isOrdered_ = false, planned_ = 0, next_ = 0;
        lead_.to(road);
        step_ = Step::ToThem;
        report("getaway: m to the robbers ", name, static_cast<int64_t>((road - n.place).flat()));
        sayLonger(name, "they need a driver. Hurry");
    }
    static Vec placeOfRow(int row) { return {tables::placeAt[row][0], tables::placeAt[row][1], tables::placeAt[row][2]}; }

    int heat() const { return getawayHeat ? getawayHeat + 1 : least(leastHeat + done_, mostHeat); }

    void order(const Now& n) {
        uint32_t taken = 0;
        for (int s = 0; planned_ < mostRobbers && (s = WayIn::seatFor(n, wait_, taken)) >= 0; planned_++) taken |= 1u << s;
        if (!planned_) {
            if (n.ms > next_) next_ = n.ms + 5000, say("Getaway", "no free seat in this one");
            return;
        }
        isOrdered_ = true;
        const Vec side = Vec{lead_.goal().y - wait_.y, wait_.x - lead_.goal().x, 0}.unit();
        const int first = static_cast<int>(chance() * (size(looks) - 0.01f));
        for (int i = 0; i < planned_; i++) {
            Vec at = wait_ + side * (1.4f * static_cast<float>(i - 1));
            float ground;
            if (surfaceBelow(at + Vec{0, 0, 3}, ground) && size(ground - wait_.z) < 4) at.z = ground;
            if (maker::add({.kind = Kind::Person, .model = looks[(first + i) % size(looks)], .place = at, .heading = headingOf(lead_.goal() - at), .tag = i, .done = came})) coming_++;
        }
    }
    static void came(Handle h, int tag);

public:
    void add(Handle h, int tag) {
        coming_ = most(0, coming_ - 1);
        if (!h) return;
        if (count_ == mostRobbers || step_ != Step::ToThem) return remove(h);
        jobs::calm(h);
        native(Fact::StandStill, h, -1);
        player::armSoon(h, guns[tag % size(guns)]);
        one_[count_++] = {h, world::markOf(h, joaat("blip_style_friendly")), {}, 0};
    }

private:
    void toThem(const Now& n) {
        const float far = (lead_.goal() - n.place).flat();
        jobs::showMeters("Robbery", far);
        if (far < 250) jobs::light(lead_.goal(), 255, 70, 50);
        if (far < 130 && !isOrdered_ && n.isDriving) order(n);
        if (!isOrdered_ || coming_) return;
        if (!count_) return lost(n, "they did not come");
        if (far > 25 || !n.isDriving || n.velocity.size() > 3) return;
        step_ = Step::GettingIn, since_ = n.ms, share_ = 1, away_ = 0, speed_ = 0, calmSince_ = 0, hadStars_ = false;
        lead_.off();
        alarm(n);
    }
    void alarm(const Now& n) {
        player::holdStars = 0; // or nobody could ever lose them
        const int now = native<int>(Fact::WantedLevel, n.player);
        heat_ = most(heat(), now);
        report("getaway: stars ", "", heat_), report("getaway: robbers ", "", count_);
        if (now < heat_) player::stars = heat_, player::starsChanged();
    }

    // ---------------------------------------------------------------- in and out of the vehicle
    bool isIn(const Now& n, const Robber& r) const { return n.car && native<Handle>(Fact::CarOf, r.who, false) == n.car; }
    int inside(const Now& n) const {
        int in = 0;
        for (int i = 0; i < count_; i++) in += isIn(n, one_[i]);
        return in;
    }
    // Everybody into the vehicle that the player has now, also after a change of vehicles.
    void board(const Now& n) {
        uint32_t taken = 0;
        for (int i = 0; i < count_; i++) taken |= one_[i].way.bit();
        for (int i = 0; i < count_; i++) {
            Robber& r = one_[i];
            const Handle in = native<Handle>(Fact::CarOf, r.who, false);
            if (n.car && in == n.car) {
                if (r.way.isOn()) report(r.way.wasPut() ? "getaway: was put in, ms after the order: " : "getaway: got in, ms after the order: ", "", static_cast<int64_t>(n.ms - r.way.since()));
                r.way.stop(), world::unmark(r.mark), r.mark = 0;
                continue;
            }
            if (!n.isDriving || n.velocity.size() > 5 || (placeOf(r.who) - n.place).flat() > 35) {
                if (r.way.isOn() && !in) native(Fact::TasksStop, r.who, 0, 0, 1, 1, 0), native(Fact::StandStill, r.who, -1);
                r.way.stop();
                continue;
            }
            if (r.way.isOn()) {
                r.way.frame(n, r.who);
                continue;
            }
            if (n.ms < r.next) continue;
            const int seat = WayIn::seatFor(n, placeOf(r.who), taken);
            if (seat < 0) continue;
            if (in) native(Fact::CarLeave, r.who, 0, 0), r.next = n.ms + 1500;
            else r.way.begin(n, r.who, seat, 3), taken |= r.way.bit();
        }
    }

    void gettingIn(const Now& n) {
        board(n);
        const int in = inside(n);
        if (native<int>(Fact::WantedLevel, n.player) > 0) hadStars_ = true;
        char text[16];
        Text(text) << in << " / " << count_;
        showScore("Robbers", text, true);
        const bool hasLeft = (wait_ - n.place).flat() > 60;
        if (!in && hasLeft) return lost(n, "you left without them");
        if (in < count_ && !hasLeft && n.ms - since_ < 20000) return;
        if (!in) return lost(n, "they did not get in");
        for (int i = 0; i < count_; i++) // whoever stays behind is on their own
            if (!isIn(n, one_[i])) world::unmark(one_[i].mark), jobs::letGo(one_[i].who), drop(i--);
        step_ = Step::Chase;
        say("Getaway", "go, go, go. Lose the police");
    }

    // ---------------------------------------------------------------- on the way
    // true: at the wheel, with somebody inside.
    bool isOnTheWay(const Now& n) {
        board(n);
        if (n.isDriving && inside(n)) return away_ = 0, feel(n), true;
        speed_ = 0, calmSince_ = 0;
        float far = 1e6f;
        for (int i = 0; i < count_; i++) far = least(far, (placeOf(one_[i].who) - n.place).flat());
        away_ += n.seconds;
        showScore("Back to the robbers", most(0.0f, 40 - away_), " s", true);
        if (away_ > 40 || far > 250) lost(n, "they went on without you");
        return false;
    }
    // Each hard hit costs a part of the money: it flies out of the bags.
    void feel(const Now& n) {
        const float speed = n.velocity.size(), hit = speed_ - speed - 17 * n.seconds; // no brakes are that good
        speed_ = speed;
        if (hit > 2) share_ = most(0.3f, share_ - hit * 0.012f);
        char text[16];
        Text(text) << '$' << worth(inside(n));
        showScore("Your share", text);
    }
    int worth(int in) const { return static_cast<int>(static_cast<float>(heat_ * 200 * (in + 1)) * share_ / 10) * 10; }

    void chase(const Now& n) {
        if (!isOnTheWay(n)) return;
        showScore("Police", "lose them", true);
        if (native<int>(Fact::WantedLevel, n.player) > 0) return calmSince_ = 0, hadStars_ = true, void();
        if (!calmSince_) calmSince_ = n.ms;
        if (n.ms - calmSince_ < (hadStars_ ? 2500 : 15000)) return; // the first stars need a moment
        report(hadStars_ ? "getaway: they are lost, s after the start: " : "getaway: no stars came, s after the start: ", "", static_cast<int64_t>((n.ms - since_) / 1000));
        step_ = Step::ToHideout, tries_ = 0, isLed_ = false;
    }
    // A road somewhere, one try in each frame, nearer each time.
    bool findHideout(const Now& n) {
        constexpr int patience = 90;
        const float far = (500 + chance() * 700) * (1 - static_cast<float>(tries_) / patience * 0.7f);
        Vec to;
        const bool isRoad = jobs::roadAt(n.place + ahead((chance() * 2 - 1) * pi) * far, to);
        const float way = (to - n.place).flat();
        if (isRoad && way > 130 && way < 2000) return lead_.to(to), isLed_ = true, say("Getaway", "nobody behind us. To the hideout"), true;
        if (++tries_ >= patience) lead_.to(n.place), isLed_ = true; // then right here
        return isLed_;
    }
    void toHideout(const Now& n) {
        if (!isOnTheWay(n)) return;
        if (native<int>(Fact::WantedLevel, n.player) > 0) {
            lead_.off(), step_ = Step::Chase, calmSince_ = 0, hadStars_ = true;
            return say("Getaway", "not with the police behind us");
        }
        if (!isLed_ && !findHideout(n)) return;
        const Vec d = lead_.goal() - n.place;
        const float far = d.flat();
        jobs::showMeters("Hideout", far);
        if (far < 250) jobs::light(lead_.goal(), 90, 255, 120);
        if (far > 18 || size(d.z) > 8 || n.velocity.size() > 2) return;
        paid_ = worth(inside(n));
        for (int i = 0; i < count_; i++) native(Fact::CarLeave, one_[i].who, 0, 0);
        step_ = Step::GettingOut, since_ = n.ms;
    }
    void gettingOut(const Now& n) {
        showScore("Robbers", "get out", true);
        for (int i = 0; i < count_; i++) {
            if (!native<Handle>(Fact::CarOf, one_[i].who, false)) continue;
            if (n.ms - since_ < 7000) return;
            setPlace(one_[i].who, n.place + beside(n.heading) * (2.5f + static_cast<float>(i))); // the door does not open
        }
        earned_ += paid_, done_++;
        report("getaway: dollars ", "", paid_);
        celebrate(share_ > 0.97f ? "Not a scratch. Your share" : "Your share", static_cast<float>(paid_), " dollars");
        player::pay(paid_);
        scatter(), lead_.off(), rest(n, 6000);
    }

    Step step_ = Step::Off;
    Robber one_[mostRobbers] = {};
    jobs::Lead lead_;
    Vec wait_; // where they stand
    uint64_t next_ = 0, since_ = 0, calmSince_ = 0;
    int count_ = 0, coming_ = 0, planned_ = 0, tries_ = 0, last_ = -1, done_ = 0, heat_ = 0, earned_ = 0, paid_ = 0;
    float share_ = 1, away_ = 0, speed_ = 0;
    bool isOrdered_ = false, isLed_ = false, hadStars_ = false;
};
constinit Getaway run = {};
void Getaway::came(Handle h, int tag) { run.add(h, tag); }

}

const Power getawayPower = {"Getaway driver", [] { return run.isOn(); }, [](const Now& n) { run.frame(n); }, [] { return run.end(), true; }};

void toys::getaway() {
    if (run.isOn()) return say("Getaway", "over"), run.end();
    run.begin(powers::now());
}
void toys::anotherGetaway() { run.another(powers::now()); }
bool toys::isGetaway() { return run.isOn(); }
void toys::tellGetaway(int, Text& out) { run.tell(out); }

// Fast, with four doors.
void toys::bringGetawayCar() {
    static constexpr uint64_t cars_[] = {0x006fb8715d528cae, 0xfd47a5ec186f2e11, 0x973e6181f0d879dd, 0xfc18bb001eeeab2f};
    static int which = -1;
    which = (which + 1) % size(cars_);
    cars::bring(cars_[which], nullptr, "Getaway car");
}

}
