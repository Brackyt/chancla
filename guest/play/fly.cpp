// A vehicle that flies. R2 and L2 are gas and brakes as always, the left stick steers, and pulled back it goes up. On its
// wheels it drives as the game has it.
#include "menu.h"
#include "parts.h"
#include "toys.h"

namespace chancla {

int toys::flying, toys::flySpeed = 250, toys::flyInverted;

namespace {

using namespace toys;

class Wings {
public:
    void frame(const Now& n) {
        if (!flying || !n.isDriving || n.isDead || n.inScene) return land(n);
        if (car_ != n.car) land(n), car_ = n.car, isUp_ = false, wantsUp_ = !wasTold_, pulledSince_ = 0;
        const Sticks s = pad::sticks();
        const float height = native<float>(Fact::HeightAbove, n.car, false), under = -n.carThing.low().z, stick = flyInverted ? -s.leftY : s.leftY;
        if (!isUp_) {
            // The left stick also steers on the road, so it has to be pulled back clearly.
            if (stick < 0.75f) pulledSince_ = 0;
            else if (!pulledSince_) pulledSince_ = n.ms;
            if (!wantsUp_ && !(pulledSince_ && n.ms - pulledSince_ > 180) && height < under + 2.5f) return;
            if (!wasTold_) say("Flying car", "left stick back: up. R2: gas"), wasTold_ = true;
            isUp_ = true, wantsUp_ = false, liftUntil_ = n.ms + 700;
            speed_ = n.velocity.dot(n.carThing.forward()), heading_ = headingOf(n.carThing.forward()), nose_ = 0, bank_ = 0;
            native(Fact::Wake, n.car);
        }
        fly(n, s, stick, height - under);
    }
    void land(const Now&) {
        if (isUp_ && exists(car_)) native(Fact::SetSpin, car_, Vec{});
        isUp_ = false;
        if (!flying) wasTold_ = false, car_ = {};
    }
    bool isOn() const { return flying || isUp_ || car_; }

private:
    void fly(const Now& n, const Sticks& s, float stick, float room) {
        const float dt = n.gameSeconds, fastest = static_cast<float>(flySpeed) / 3.6f, gas = s.r2 - s.l2;
        const Thing& t = n.carThing;
        // Whatever it ran into took some of the speed.
        speed_ = clamp(speed_, -20, n.velocity.size() + 6);
        if (gas > 0.05f) speed_ += (6 + 24 * (1 - clamp(speed_ / fastest, 0, 1))) * gas * dt;
        else if (gas < -0.05f) speed_ += (speed_ > 0 ? 34 : 9) * gas * dt;
        else speed_ *= 1 - clamp(0.4f * dt, 0, 1);
        speed_ = clamp(speed_, -14, fastest);

        const float part = clamp(speed_ / 22, 0, 1), sharp = 1.5f - 0.7f * clamp(speed_ / 80, 0, 1);
        const float smooth = clamp(4 * dt, 0, 1);
        nose_ = mix(nose_, stick * 0.75f * part, smooth), bank_ = mix(bank_, s.leftX * 0.75f * part, smooth);
        // It turns with the wheel, but not ahead of the vehicle itself.
        const float turning = -s.leftX * sharp;
        heading_ = turned(heading_ + turning * dt);
        const float off = turned(headingOf(t.forward()) - heading_);
        if (size(off) > 0.5f) heading_ = turned(headingOf(t.forward()) - (off > 0 ? 0.5f : -0.5f));

        const Vec flat = ahead(heading_), side = beside(heading_), up = {0, 0, 1};
        const Vec forward = flat * cosine(nose_) + up * sine(nose_), level = up * cosine(nose_) - flat * sine(nose_), top = level * cosine(bank_) + side * sine(bank_);
        Vec v = forward * speed_;
        v.z += stick * 9 * (1 - part); // slow, it goes straight up and down like a lift
        if (n.ms < liftUntil_) v.z = most(v.z, 5.0f);
        constexpr float highest = 1200;
        if (t.place().z > highest) v.z = least(v.z, 0.0f);
        setVelocity(n.car, mix(n.velocity, v, clamp(7 * dt, 0, 1)) + Vec{0, 0, gravity * dt});
        const Vec wrong = t.forward().cross(forward) + t.up().cross(top);
        native(Fact::SetSpin, n.car, wrong * 5 + Vec{0, 0, turning});
        showScore("Height", most(room, 0.0f), " m");
        showScore("Speed", size(speed_) * 3.6f, " km/h");
        // Down on its wheels: from here on it drives.
        if (room < 0.25f && stick < 0.2f && n.ms > liftUntil_ && t.up().z > 0.8f) land(n);
    }

    Handle car_ = {};
    bool isUp_ = false, wantsUp_ = false, wasTold_ = false;
    float speed_ = 0, heading_ = 0, nose_ = 0, bank_ = 0;
    uint64_t pulledSince_ = 0, liftUntil_ = 0;
};
constinit Wings wings = {};

}

const Power flyPower = {"Flying car", [] { return wings.isOn(); }, [](const Now& n) { wings.frame(n); }, [] { return flying = 0, wings.land(powers::now()), true; }};

}
