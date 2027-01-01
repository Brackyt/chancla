// The taxi job: somebody on the street wants a ride, says how it should be, and pays for it. Any vehicle with a free seat will do.
#include "cars.h"
#include "cast.h"
#include "menu.h"
#include "player.h"
#include "toys.h"
#include "world.h"

namespace chancla {

namespace {

using namespace toys;

constexpr uint32_t waving = joaat("ambient@scenarios@stand@cheer@female_a@average@base");

class Job {
public:
    void begin(const Now& n) {
        if (n.inMission) return say("Taxi", "not during a mission");
        hadOwn_ = world::waypointAt(own_);
        step_ = Step::Looking, tries_ = earned_ = 0, next_ = 0;
        say("Taxi", n.isDriving ? "looking for somebody" : "sit at the wheel, somebody will want a ride");
    }
    void end() {
        if (step_ == Step::Off) return;
        letGo(), leadNowhere();
        if (Vec other; hadOwn_ && !world::waypointAt(other)) native(Fact::WaypointSet, own_.x, own_.y, own_.z, 0);
        step_ = Step::Off;
        if (earned_ > 0) celebrate(isRecord(bestTaxi, static_cast<float>(earned_)) ? "Best shift ever" : "This shift", static_cast<float>(earned_), " dollars");
    }
    void another(const Now& n) {
        letGo(), leadNowhere();
        rest(n, 500);
        say("Taxi", "looking for somebody else");
    }
    bool isOn() const { return step_ != Step::Off; }
    void tell(Text& out) const {
        if (!isOn()) return void(out << "start");
        out << '$' << earned_;
    }

    void frame(const Now& n) {
        if (n.inMission || n.isDead) return say("Taxi", "over"), end();
        if (n.inScene) return;
        if (hasCustomer() && (!exists(who_) || native<bool>(Fact::IsDead, who_, true))) {
            if (exists(who_)) {
                if (const Handle in = native<Handle>(Fact::CarOf, who_, false)) setPlace(who_, placeOf(in) + beside(n.heading) * 2.5f); // or the seat stays taken
                native(Fact::PersonFree, &who_);
            }
            who_ = {}, leadNowhere();
            say("Taxi", "that customer pays nothing any more");
            return rest(n, 4000);
        }
        switch (step_) {
        case Step::Off: return;
        case Step::Resting:
            if (n.ms > next_) step_ = Step::Looking, tries_ = 0;
            return;
        case Step::Looking: return look(n);
        case Step::ToThem: return toThem(n);
        case Step::GettingIn: return gettingIn(n);
        case Step::Asking: return ask(n);
        case Step::ToPlace: return toPlace(n);
        case Step::GettingOut: return gettingOut(n);
        }
    }

private:
    enum class Step : uint8_t { Off, Resting, Looking, ToThem, GettingIn, Asking, ToPlace, GettingOut };
    enum class Wish : uint8_t { Easy, Fast, Wild, Soft, count };

    bool hasCustomer() const { return step_ >= Step::ToThem; }
    void rest(const Now& n, uint64_t ms) { step_ = Step::Resting, next_ = n.ms + ms; }
    void lead(const Vec& to) { goal_ = to, leads_ = true, native(Fact::WaypointSet, to.x, to.y, to.z, 0); }
    // Only the waypoint that is ours. The player may have set another one by now.
    void leadNowhere() {
        if (Vec now; leads_ && world::waypointAt(now) && (now - goal_).flat() < 20) native(Fact::WaypointOff);
        leads_ = false;
    }
    void letGo() {
        world::unmark(mark_), mark_ = 0;
        if (!hasCustomer() || !exists(who_)) return void(who_ = {});
        native(Fact::CalmPerson, who_, false), native(Fact::KeepTask, who_, false);
        if (native<Handle>(Fact::CarOf, who_, false)) native(Fact::CarLeave, who_, 0, 0);
        else native(Fact::TasksStop, who_, 0, 0, 1, 1, 0), native(Fact::Wander, who_, -1000.0f, 0);
        native(Fact::PersonFree, &who_); // the game may take them away again
        who_ = {};
    }

    // Somebody who walks beside a road, not too near. When nobody is that far away, nearer ones will do.
    void look(const Now& n) {
        showScore("Taxi", "looking");
        if (!n.isDriving || n.ms < next_) return;
        next_ = n.ms + 250;
        const float notNearer = most(20.0f, 120 - static_cast<float>(tries_) * 8);
        static Near near[6];
        const int found = nearest(Kind::Person, n.place, 260, near, size(near), [&](Thing t) {
            return t != n.body && t.isStreet() && t.isHuman() && t.isOut() && (t.place() - n.place).flat() > notNearer && !passed_.has(t.id(), n.ms) && !wasHere(t.id()) && !cast::isPolice(t);
        });
        for (int i = 0; i < found; i++) {
            const Handle h = handleOf(near[i].thing);
            Vec road;
            if (h && !native<bool>(Fact::IsDead, h, true) && !native<Handle>(Fact::CarOf, h, false) && !cast::isOurs(h) && !cars::isEscort(h) && roadAt(near[i].place, road) &&
                (road - near[i].place).flat() < 18 && size(road.z - near[i].place.z) < 4)
                return take(n, h, near[i].place);
            passed_.add(near[i].thing.id(), n.ms);
        }
        if (++tries_ == 60) say("Taxi", "nobody here. Drive to where people are");
    }
    bool wasHere(uint32_t id) const { // not the same ones again right away
        for (const uint32_t b : before_)
            if (b == id) return true;
        return false;
    }
    void take(const Now& n, Handle h, const Vec& where) {
        before_[turn_ = (turn_ + 1) % size(before_)] = thingOf(h).id();
        who_ = h, step_ = Step::ToThem, waves_ = false, next_ = 0;
        keep(h);
        native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true);
        stay();
        mark_ = world::markOf(h, joaat("blip_style_friendly"));
        lead(where);
        say("Taxi", static_cast<int64_t>((where - n.place).flat()), " m to your customer");
    }
    void stay() { native(Fact::TasksStop, who_, 0, 0, 1, 1, 0), native(Fact::StandStill, who_, -1); }

    void toThem(const Now& n) {
        const Vec at = placeOf(who_), d = at - n.place;
        const float far = d.flat();
        if (far > 600) return another(n);
        native(Fact::LightNow, at + Vec{0, 0, 2.6f}, 255, 190, 30, 7.0f, 22.0f);
        showMeters("Customer", far);
        if (far < 80 && !waves_ && cast::clipReady(waving)) waves_ = true, cast::playClip(who_, waving);
        if (far > 15 || size(d.z) > 6 || !n.isDriving || n.velocity.size() > 2.5f) return;
        seat_ = freeSeat(n);
        if (seat_ < 0) {
            if (n.ms > next_) next_ = n.ms + 5000, say("Taxi", "no free seat in this one");
            return;
        }
        report("taxi: seat ", "", seat_), report("taxi: seats in this vehicle ", "", native<int>(Fact::CarSeats, n.carThing.model()));
        ride_ = n.car, since_ = n.ms, isPut_ = false, step_ = Step::GettingIn;
        native(Fact::TasksStop, who_, 0, 0, 1, 1, 0);
        native(Fact::CarEnter, who_, ride_, -1, seat_, 2.0f, 1);
    }
    // Behind first, but only where there is a real seat: the further ones can be outside, on the bonnet or the boot.
    static int freeSeat(const Now& n) {
        const int seats = native<int>(Fact::CarSeats, n.carThing.model());
        static constexpr int order[] = {2, 1, 0};
        for (const int s : order)
            if (s + 1 < seats && (s == 0 || cars::seatKind(n.car, s) == cars::Seat::Inside) && native<bool>(Fact::CarSeatFree, n.car, s)) return s;
        return -1;
    }

    void gettingIn(const Now& n) {
        showScore("Customer", "gets in", true);
        const uint64_t age = n.ms - since_;
        if (native<Handle>(Fact::CarOf, who_, false) == ride_) {
            world::unmark(mark_), mark_ = 0, leadNowhere();
            report(isPut_ ? "taxi: put into the seat, ms after the order: " : "taxi: got in, ms after the order: ", "", static_cast<int64_t>(age));
            return step_ = Step::Asking, tries_ = 0, void();
        }
        if (n.car != ride_ || (placeOf(who_) - n.place).flat() > 30) return stay(), waves_ = false, step_ = Step::ToThem, void();
        // Something is in the way of the door.
        if (age > 9000 && !isPut_) isPut_ = true, native<bool>(Fact::CarSeatFree, ride_, seat_) ? native(Fact::SeatIn, who_, ride_, seat_) : void();
        if (age > 12000) another(n);
    }

    static bool roadAt(const Vec& near, Vec& road) {
        alignas(16) static Vec place;
        alignas(16) static float heading[4];
        place = {}, heading[0] = 0;
        const bool isRoad = native<bool>(Fact::RoadNear, near, &place, &heading[0], 1, 3.0f, false) && place.isSane() && (place.x != 0 || place.y != 0);
        road = place;
        return isRoad;
    }
    // Where to: a road somewhere, one try in each frame, nearer each time.
    void ask(const Now& n) {
        constexpr int patience = 90;
        const float far = (500 + chance() * 1000) * (1 - static_cast<float>(tries_) / patience * 0.7f);
        const Vec wish = n.place + ahead((chance() * 2 - 1) * pi) * far;
        Vec to;
        const bool isRoad = roadAt(wish, to);
        const float way = (to - n.place).flat();
        if (!isRoad || way < 150 || way > 2500 || (tries_ < patience / 2 && (to - wish).flat() > 150)) {
            if (++tries_ >= patience) report("taxi: no road was found to go to"), say("Taxi", "they changed their mind"), letGo(), rest(n, 4000);
            return;
        }
        // The streets are about a third longer than the straight way.
        const float streets = way * 1.35f;
        static constexpr const char* lines[] = {"no hurry, just drive", "step on it, I am late", "scare me, I pay well for that", "slowly please, I feel sick"};
        wish_ = static_cast<Wish>(least(static_cast<int>(chance() * static_cast<float>(Wish::count)), static_cast<int>(Wish::count) - 1));
        fare_ = static_cast<int>(20 + streets * 0.12f), left_ = 15 + streets / 19;
        comfort_ = 1, thrill_ = 0, speed_ = n.velocity.size(), away_ = 0;
        lead(to);
        report("taxi: m to go ", "", static_cast<int64_t>(way)), report("taxi: roads looked at ", "", tries_ + 1);
        step_ = Step::ToPlace;
        sayLonger("Customer", lines[static_cast<int>(wish_)]);
    }

    // What the ride feels like from the back seat.
    void feel(const Now& n) {
        const float speed = n.velocity.size(), hit = speed_ - speed - 17 * n.seconds; // no brakes are that good
        speed_ = speed;
        if (hit > 0.3f) comfort_ -= hit * 0.04f, thrill_ += hit * 0.02f;
        const Vec f = n.carThing.forward(), v = n.velocity;
        const float flat = v.flat(), along = (v.x * f.x + v.y * f.y) / most(flat * f.flat(), 0.1f);
        const bool slides = flat > 8 && along > 0 && along < 0.96f, flies = native<float>(Fact::HeightAbove, n.car, false) > 2.2f;
        thrill_ += n.gameSeconds * ((flat > 33 ? 0.025f : 0) + (flat > 50 ? 0.03f : 0) + (slides ? 0.08f : 0) + (flies ? 0.25f : 0));
        comfort_ -= n.gameSeconds * ((flat > 33 ? 0.02f : 0) + (slides ? 0.03f : 0) + (flies ? 0.1f : 0));
        comfort_ = clamp(comfort_, 0, 1), thrill_ = clamp(thrill_, 0, 1);
        left_ -= n.gameSeconds;
    }
    void toPlace(const Now& n) {
        if (native<Handle>(Fact::CarOf, who_, false) != ride_) return leaves(n, "got out on the way, and did not pay");
        if (n.car != ride_ || !n.isDriving) {
            away_ += n.seconds;
            showScore("Back to your customer", most(0.0f, 30 - away_), " s", true);
            if (away_ > 30) leaves(n, "had enough of waiting, and did not pay");
            return;
        }
        away_ = 0;
        feel(n);
        const Vec d = goal_ - n.place;
        const float far = d.flat();
        char fare[16];
        Text(fare) << '$' << fare_;
        showMeters("To go", far), showScore("Fare", fare);
        if (wish_ == Wish::Fast) showScore("Time left", most(0.0f, left_), " s");
        if (wish_ == Wish::Wild) showPart("Thrill", thrill_);
        if (wish_ == Wish::Soft) showPart("Comfort", comfort_);
        for (int i = 0; far < 250 && i < 5; i++) native(Fact::LightNow, goal_ + Vec{0, 0, 1 + static_cast<float>(i) * 3.5f}, 255, 190, 30, 9.0f, 24.0f);
        const bool isIll = wish_ == Wish::Soft && comfort_ <= 0;
        if (isIll && n.velocity.size() < 3) return leaves(n, "felt sick, and did not pay");
        if (far > 18 || size(d.z) > 8 || n.velocity.size() > 2) return;
        native(Fact::CarLeave, who_, 0, 0);
        step_ = Step::GettingOut, since_ = n.ms;
    }
    static void showMeters(const char* name, float far) {
        char text[16];
        Text(text) << static_cast<int>(far) << " m";
        showScore(name, text, true);
    }
    static void showPart(const char* name, float part) {
        char text[16];
        Text(text) << static_cast<int>(part * 100) << " %";
        showScore(name, text);
    }
    void leaves(const Now& n, const char* why) { say("Customer", why), letGo(), leadNowhere(), rest(n, 5000); }

    void gettingOut(const Now& n) {
        showScore("Customer", "gets out", true);
        if (native<Handle>(Fact::CarOf, who_, false)) {
            if (n.ms - since_ < 7000) return;
            setPlace(who_, n.place + beside(n.heading) * 2.5f); // the door does not open
        }
        const float tips[] = {comfort_ > 0.7f ? 0.25f : 0, left_ > 0 ? 0.8f : 0, thrill_ * 2, comfort_};
        const float tip = tips[static_cast<int>(wish_)];
        const int all = fare_ + static_cast<int>(static_cast<float>(fare_) * tip);
        earned_ += all;
        report("taxi: dollars ", "", all);
        celebrate(tip > 0.6f ? "Fare and a big tip" : tip > 0.05f ? "Fare and tip" : "Fare", static_cast<float>(all), " dollars");
        player::pay(all);
        letGo(), leadNowhere(), rest(n, 5000);
    }

    Step step_ = Step::Off;
    Wish wish_ = Wish::Easy;
    Handle who_ = {}, ride_ = {};
    PassedOver passed_ = {};
    uint32_t before_[8] = {};
    int turn_ = 0;
    Vec goal_, own_; // own: the waypoint that was there before
    uint64_t next_ = 0, since_ = 0;
    int tries_ = 0, mark_ = 0, seat_ = 0, fare_ = 0, earned_ = 0;
    float comfort_ = 1, thrill_ = 0, left_ = 0, speed_ = 0, away_ = 0;
    bool waves_ = false, leads_ = false, hadOwn_ = false, isPut_ = false;
};
constinit Job job = {};

}

const Power taxiPower = {"Taxi", [] { return job.isOn(); }, [](const Now& n) { job.frame(n); }, [] { return job.end(), true; }};

void toys::taxi() {
    if (job.isOn()) return say("Taxi", "over"), job.end();
    job.begin(powers::now());
}
void toys::anotherCustomer() { job.another(powers::now()); }
bool toys::isTaxi() { return job.isOn(); }
void toys::tellTaxi(int, Text& out) { job.tell(out); }

namespace {

// The game's taxis, by the names of their companies.
struct TaxiKind { uint64_t model; CarLook look; };
#define STANIER(company) {0xbf0a70c52349c98f, {joaat("stanierg2_taxi_" company), joaat("stanierg2_taxi_clean"), joaat("stanierg2_taxi_used"), joaat("stanierg2_base_spec")}}
#define MINIVAN(company) {0xafb9906d03f76a66, {joaat("minivan_taxi_" company), joaat("minivan_taxi_clean"), joaat("minivan_taxi_used"), joaat("minivan_base_spec")}}
#define VIVANITE(company) {0xbcaf15c845737bdd, {joaat("vivanite_taxi_" company), joaat("vivanite_taxi_main"), 0, joaat("vivanite_base_spec")}}
constexpr TaxiKind taxis[] = {
    STANIER("kaufmancab"), MINIVAN("goodtime"), VIVANITE("ambercabco"), STANIER("paradisetaxi"), MINIVAN("keylento"), STANIER("viceairport"),
    {0xf6a2671db763f034, {joaat("allander_brand_goodtimetaxi"), joaat("allander_taxi_clean"), joaat("allander_taxi_used"), joaat("allander_base_spec")}},
    STANIER("ambercabco"), MINIVAN("belville"), VIVANITE("kaufman"), STANIER("goodtimetaxi"), MINIVAN("paradise"), STANIER("archavenue"),
    {0x1226efafee3cce80, {joaat("granger_brand_paradisetaxi"), joaat("granger_taxi_clean"), joaat("granger_taxi_used"), joaat("granger_base_spec")}},
    STANIER("keylento"), MINIVAN("viceairport"), VIVANITE("goodtime"), STANIER("belville"), MINIVAN("kaufmancab"), VIVANITE("paradise"), STANIER("portgellhorn"),
    MINIVAN("ambercabco"), VIVANITE("viceinternationalairport"), MINIVAN("archavenue")};
#undef STANIER
#undef MINIVAN
#undef VIVANITE

}

void toys::bringTaxi() {
    static int which = -1;
    which = (which + 1) % size(taxis);
    cars::bring(taxis[which].model, nullptr, "Taxi", false, &taxis[which].look);
}

}
