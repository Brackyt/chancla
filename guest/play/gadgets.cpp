// A vehicle that nobody sees, and one that nothing stops: others let it through, and are solid again behind it.
#include "cars.h"
#include "menu.h"
#include "toys.h"

namespace chancla {

int cars::hidden, cars::passing;
constexpr const char* const cars::passNames[] = {"Off", "Other vehicles", "Vehicles and people", "Things too"};

namespace {

using namespace cars;

class Unseen {
public:
    void frame(const Now& n) {
        const int to = n.car && !toys::ufo ? hidden : 0; // the UFO hides it in its own way
        if (car_ && (n.car != car_ || to != is_)) end();
        if (!to || n.ms < next_) return;
        next_ = n.ms + 300, car_ = n.car, is_ = to;
        native(Fact::Alpha, car_, to == 1 ? 60 : 0, false);
    }
    void end() {
        if (exists(car_) && !toys::ufo) native(Fact::AlphaEnd, car_), native(Fact::Visible, car_, true);
        car_ = {}, is_ = 0, next_ = 0;
    }
    bool isOn() const { return static_cast<bool>(car_); }

private:
    Handle car_ = {};
    int is_ = 0;
    uint64_t next_ = 0;
};
constinit Unseen unseen_ = {};

class Through {
public:
    void frame(const Now& n) {
        // The snake has its own rules for who touches whom.
        if (car_ && (n.car != car_ || !passing || passing < was_ || toys::tail)) end();
        if (!passing || !n.isDriving || toys::tail || n.ms < next_) return;
        next_ = n.ms + 60, car_ = n.car, was_ = passing;
        const float speed = n.velocity.size();
        look(n, Kind::Car, 22 + speed * 0.7f);
        if (passing >= 2) look(n, Kind::Person, 12 + speed * 0.5f);
        if (passing >= 3) look(n, Kind::Object, 12 + speed * 0.5f);
        for (int i = 0; i < count_; i++)
            if (n.ms - one_[i].seenAt > 1000) letGo(i--);
    }
    void end() {
        while (count_) letGo(0);
        car_ = {}, next_ = 0;
    }
    bool isOn() const { return car_ || count_; }

private:
    void look(const Now& n, Kind kind, float reach) {
        static Near near[32];
        const Vec ahead_ = n.place + n.velocity * 0.25f;
        const int found = nearest(kind, ahead_, reach, near, size(near), [&](Thing t) { return t != n.carThing && t != n.body && (kind != Kind::Person || t.isOut()); });
        for (int i = 0; i < found; i++) {
            const uint32_t id = near[i].thing.id();
            int k = 0;
            while (k < count_ && one_[k].id != id) k++;
            if (k == count_) {
                if (count_ == size(one_)) return;
                const Handle h = handleOf(near[i].thing);
                // What we put down and hold, a ramp for one, stays what it is. And whoever sits in here comes along.
                if (!h || (kind == Kind::Object && isHeld(h)) || (kind == Kind::Person && rideOf(h) == n.car)) continue;
                one_[count_++] = {h, id, n.ms, 0};
            }
            One& o = one_[k];
            o.seenAt = n.ms;
            if (n.ms < o.askAt) continue;
            o.askAt = n.ms + 500; // somebody else may have ended it for this vehicle
            native(Fact::PassThrough, o.h, n.car, false);
        }
    }
    void letGo(int i) {
        if (exists(one_[i].h)) native(Fact::PassEnd, one_[i].h);
        one_[i] = one_[--count_];
    }
    struct One { Handle h; uint32_t id; uint64_t seenAt, askAt; };
    One one_[96] = {};
    int count_ = 0, was_ = 0;
    Handle car_ = {};
    uint64_t next_ = 0;
};
constinit Through through = {};

}

const Power gadgetsPower = {"Gadgets", [] { return hidden || passing || unseen_.isOn() || through.isOn(); }, [](const Now& n) { unseen_.frame(n), through.frame(n); },
                            [] { return hidden = passing = 0, unseen_.end(), through.end(), true; }};

}
