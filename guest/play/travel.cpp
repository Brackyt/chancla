#include "travel.h"

#include "catalog.h"

namespace chancla {

int travel::withCar = 1;

namespace {

enum class Step { Idle, Load, Ground, Watch };

class Trip {
public:
    bool isBusy() const { return step_ != Step::Idle && step_ != Step::Watch; }
    bool isOn() const { return step_ != Step::Idle; }

    bool begin(const char* name, const Vec& to, float heading, travel::How how, void (*arrived)()) {
        const Now& n = powers::now();
        if (n.isDead || n.inScene) return say(name, "not right now"), false;
        if (isBusy()) return say(name, "still on the way"), false;
        name_ = name, to_ = to, heading_ = heading, how_ = how, arrived_ = arrived;
        mover_ = travel::withCar || !n.car ? n.mover() : n.player;
        from_ = placeOf(mover_), fromHeading_ = n.heading;
        last_ = from_, lastHeading_ = fromHeading_, hasLast_ = true;
        height_ = how == travel::How::FindGround ? 150 : to.z + 2;
        since_ = n.ms;
        step_ = Step::Load;
        native(Fact::LoadAround, at(height_), Vec{});
        native(Fact::LoadBall, at(height_), 20.0f, 1);
        say(name, "on the way");
        return true;
    }

    void frame(const Now& n) {
        if (step_ == Step::Idle) return;
        if (!exists(mover_)) return end();
        const uint64_t age = n.ms - since_;
        if (step_ == Step::Watch) return watch(age);
        // Held in the air above the place, without any speed, until the world is there.
        hold(mover_, true);
        setPlace(mover_, at(height_));
        setVelocity(mover_, {});
        if (age < 600) return;
        if (step_ == Step::Load) step_ = Step::Ground;
        float ground;
        if (find(n, age, ground)) return land(ground);
        if (age < (how_ == travel::How::FindGround ? 12000u : 9000u)) return;
        if (how_ == travel::How::OnGround) return land(to_.z);
        setPlace(mover_, from_);
        native(Fact::SetHeading, mover_, fromHeading_);
        problem("T2", name_, "no ground found, back again");
        end();
    }

    void end() {
        if (step_ == Step::Idle) return;
        if (exists(mover_)) setVelocity(mover_, {}), hold(mover_, false);
        native(Fact::LoadBallEnd);
        native(Fact::LoadAroundEnd);
        step_ = Step::Idle;
    }

    bool goBack() {
        if (!hasLast_) return false;
        const Vec to = last_;
        return begin("Back", to, lastHeading_, travel::How::Exact, nullptr);
    }

private:
    Vec at(float z) const { return {to_.x, to_.y, z}; }

    bool find(const Now& n, uint64_t age, float& ground) {
        switch (how_) {
        case travel::How::Exact:
            ground = to_.z - 1;
            return age > 1800;
        case travel::How::OnGround:
            return surfaceBelow(at(to_.z + 3), ground) && ground > to_.z - 15 && ground < to_.z + 4;
        case travel::How::Inside: {
            Vec hit;
            if (age < 1500 || !lineHits(to_, at(to_.z - 8), 1, n.player, hit)) return false;
            ground = hit.z;
            return true;
        }
        case travel::How::FindGround: {
            static constexpr float from[] = {1000, 800, 500, 300, 150, 50};
            if (!surfaceBelow(at(from[tries_++ % size(from)]), ground)) return false;
            // The first answer only tells how high to wait. The world loads best around the right height.
            if (size(height_ - ground) > 30) return height_ = ground + 3, native(Fact::LoadAround, at(height_), Vec{}), since_ = n.ms, false;
            return true;
        }
        }
        return false;
    }

    void land(float ground) {
        ground_ = ground;
        setPlace(mover_, at(ground + 1.0f));
        if (heading_ != travel::sameHeading) native(Fact::SetHeading, mover_, heading_);
        const bool isCar = mover_ != powers::now().player;
        if (isCar) native(Fact::CarGround, mover_, 1, 0, 0);
        end();
        step_ = Step::Watch, since_ = nowMs(), lifts_ = 0;
        if (arrived_) arrived_();
        say(name_, "here we are");
    }

    // The ground can still be missing right after it was there.
    void watch(uint64_t age) {
        if (age > 2500 || how_ == travel::How::Exact) return void(step_ = Step::Idle);
        const Vec p = placeOf(mover_);
        const bool isFar = (Vec{p.x, p.y, 0} - Vec{to_.x, to_.y, 0}).size() > 25;
        if (isFar || p.z > ground_ - 1.5f || lifts_ >= 3) return;
        lifts_++;
        setPlace(mover_, at(ground_ + 3));
        setVelocity(mover_, {});
    }

    Step step_ = Step::Idle;
    const char* name_ = "";
    Vec to_, from_, last_;
    float heading_ = 0, fromHeading_ = 0, lastHeading_ = 0, height_ = 0, ground_ = 0;
    travel::How how_ = travel::How::Exact;
    void (*arrived_)() = nullptr;
    Handle mover_;
    uint64_t since_ = 0;
    int tries_ = 0, lifts_ = 0;
    bool hasLast_ = false;
};
constinit Trip trip = {};

}

const Power travelPower = {"Teleport", [] { return trip.isOn(); }, [](const Now& n) { trip.frame(n); }, [] { return trip.end(), true; }};

bool travel::go(const char* name, const Vec& to, float heading, How how, void (*arrived)()) { return trip.begin(name, to, heading, how, arrived); }
bool travel::isBusy() { return trip.isBusy(); }
void travel::back() {
    if (!trip.goBack()) say("Back", "you did not travel yet");
}

void travel::toWaypoint() {
    const uint64_t mark = game<uint64_t>(Fact::Waypoint);
    if (!isPointer(mark) || at<uint8_t>(mark + 0x14a) != 0) return say("Waypoint", "set one on the map first");
    const Vec to = {at<float>(mark + 0xd0), at<float>(mark + 0xd4), 0};
    if (!to.isSane() || (to.x == 0 && to.y == 0)) return say("Waypoint", "set one on the map first");
    go("Waypoint", to, sameHeading, How::FindGround);
}

void travel::up() {
    const Now& n = powers::now();
    setPlace(n.mover(), n.moverThing().place() + ahead(n.heading) * 3 + Vec{0, 0, 3});
    setVelocity(n.mover(), {});
    say("Unstuck", "3 m up and ahead");
}

void travel::usePlace(int row) {
    static constexpr int inside = 13, underWater = 11;
    const float* const p = tables::placeAt[row];
    const int group = places.rows[row].group;
    go(places.name(row), {p[0], p[1], p[2]}, sameHeading, group == inside ? How::Inside : group == underWater ? How::Exact : How::OnGround);
}

constexpr Catalog places = {"Places", tables::placeRows, size(tables::placeRows), tables::placeGroups, size(tables::placeGroups), tables::placeMakes, 0, Icon::Pin, 4,
                            "Go there", travel::usePlace};

}
