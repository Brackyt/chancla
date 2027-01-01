// The gravity gun: L2 lifts what you look at, R2 throws it, letting go puts it down.
#include "menu.h"
#include "parts.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::grab, toys::grabFar = 9, toys::grabThrow = 60;

namespace {

using namespace toys;

constexpr float reach = 70;

struct Look { Vec eye, ahead; };
Look lookNow(const Now& n) {
    Vec a = {at<float>(live(Fact::CameraAhead)), at<float>(live(Fact::CameraAhead) + 4), at<float>(live(Fact::CameraAhead) + 8)};
    if (!(a.size() > 0.9f && a.size() < 1.1f)) a = ahead(n.heading);
    return {native<Vec>(Fact::CameraPlace), a.unit()};
}

class Hand {
public:
    void frame(const Now& n) {
        const bool canUse = grab && !n.car && !n.isDead && !n.inScene && !isPaused();
        const uint32_t held = pad::held();
        const bool holds = (held & button::l2) && canUse, throws = (held & button::r2) && !(before_ & button::r2);
        before_ = held;
        if (!canUse || !holds) {
            letGo(n, 0);
            isSpent_ = isSpent_ && (held & button::l2);
            return;
        }
        const Look look = lookNow(n);
        if (!who_) {
            if (!isSpent_ && n.ms >= next_) next_ = n.ms + 60, take(n, look);
            return;
        }
        // While something hangs in the air, R2 is for throwing and not for the weapon.
        pad::keepForToy(button::r2);
        if (throws) return letGo(n, static_cast<float>(grabThrow), look.ahead);
        carry(n, look);
    }
    void letGo(const Now& n, float speed, Vec way = {}) {
        if (!who_) return;
        pad::keepForToy(0);
        const Handle h = who_;
        who_ = {};
        if (!exists(h)) return;
        if (kind_ == Kind::Person) Carried::end(h);
        if (speed <= 0) {
            const Vec v = velocityOf(h);
            return setVelocity(h, v * (v.size() > 12 ? 12 / v.size() : 1));
        }
        isSpent_ = true; // L2 has to be let go before the next one
        native(Fact::Wake, h);
        setVelocity(h, way * speed + Vec{0, 0, 2.5f});
        native(Fact::SetSpin, h, Vec{chance() * 6 - 3, chance() * 6 - 3, chance() * 4 - 2});
        world::jolt(0.6f);
        report("gravity gun: thrown, after seconds ", "", static_cast<int64_t>((n.ms - since_) / 1000));
    }
    bool isOn() const { return grab || who_; }

private:
    // What is right under the middle of the screen, or else what is nearest to it.
    void take(const Now& n, const Look& look) {
        Vec where;
        Handle what = {};
        const float skip = most(0.5f, (n.place - look.eye).dot(look.ahead));
        if (!lineHits(look.eye + look.ahead * skip, look.eye + look.ahead * (skip + reach), 0x1f, n.player, where, &what)) what = {};
        if (const Handle car = rideOf(what)) what = car; // it was the driver that is in the middle of the screen
        if (!isGood(n, what)) what = nearLine(n, look);
        if (!what) return;
        const Thing t = thingOf(what);
        who_ = what, kind_ = t.kind(), since_ = n.ms, farSince_ = 0, carried_ = {};
        size_ = (t.high() - t.low()).size() / 2;
        if (kind_ != Kind::Person) {
            if (kind_ == Kind::Car) hold(what, false); // a domino or a pin
            native(Fact::Wake, what);
        }
        say("Gravity gun", "R2 throws it");
    }
    static bool isGood(const Now& n, Handle h) {
        if (!exists(h) || h == n.player) return false;
        const Thing t = thingOf(h);
        if (t.kind() != Kind::Person) return true;
        return t.isOut() && !rideOf(h);
    }
    static Handle nearLine(const Now& n, const Look& look) {
        Handle best = {};
        float least_ = 1;
        static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
        for (const Kind kind : kinds) {
            const float wide = kind == Kind::Car ? 2.2f : 1.1f;
            const Things all(kind);
            for (int i = 0; i < all.slots(); i++) {
                const Thing t = all[i];
                if (!t || t == n.body || (kind == Kind::Person && !t.isOut())) continue;
                const Vec d = t.place() - look.eye;
                const float along = d.dot(look.ahead);
                if (along < 1 || along > reach || (t.place() - n.place).size() < 1) continue;
                const float off = (d - look.ahead * along).size() / (wide + along * 0.02f);
                if (off >= least_) continue;
                const Handle h = handleOf(t);
                Vec hit;
                if (isGood(n, h) && !lineHits(look.eye, t.place() + Vec{0, 0, 0.4f}, 1, n.player, hit)) best = h, least_ = off;
            }
        }
        return best;
    }

    void carry(const Now& n, const Look& look) {
        if (!exists(who_)) return who_ = {}, pad::keepForToy(0);
        const Vec now = placeOf(who_);
        const float far = most(static_cast<float>(grabFar), size_ + 2.5f) + (n.place - look.eye).dot(look.ahead);
        Vec to = look.eye + look.ahead * far;
        float ground;
        if (surfaceBelow(Vec{to.x, to.y, most(to.z, n.place.z) + 3}, ground)) to.z = most(to.z, ground + (kind_ == Kind::Person ? 1.1f : 0.9f));
        const Vec d = to - now;
        Vec v = d * 6.5f;
        if (v.size() > 48) v = v.unit() * 48;
        if (kind_ == Kind::Person) carried_.keep(who_, to, n.ms);
        setVelocity(who_, v);
        show(n, now);
        if (kind_ == Kind::Person) return;
        // It hangs there quietly and turns slowly.
        const Vec up = thingOf(who_).up();
        native(Fact::SetSpin, who_, Vec{up.y, -up.x, 0} * 2.5f + Vec{0, 0, 0.7f});
        // What belongs to the street does not move at all.
        if (d.size() < 2) farSince_ = 0;
        else if (!farSince_) farSince_ = n.ms, from_ = d.size();
        else if (n.ms - farSince_ > 700) {
            farSince_ = 0;
            if (d.size() > from_ * 0.8f && kind_ == Kind::Object) who_ = {}, isSpent_ = true, pad::keepForToy(0), say("Gravity gun", "that one is fixed");
        }
    }
    static void show(const Now& n, const Vec& where) {
        native(Fact::LightNow, where, 90, 160, 255, 7.0f, 9.0f);
        showScore("Gravity gun", (where - n.place).size(), " m", false);
    }

    Handle who_ = {};
    Kind kind_ = Kind::Car;
    float size_ = 2, from_ = 0;
    uint32_t before_ = 0;
    uint64_t next_ = 0, since_ = 0, farSince_ = 0;
    bool isSpent_ = false;
    Carried carried_;
};
constinit Hand hand = {};

}

const Power grabPower = {"Gravity gun", [] { return hand.isOn(); }, [](const Now& n) { hand.frame(n); }, [] { return grab = 0, hand.letGo(powers::now(), 0), true; }};

}
