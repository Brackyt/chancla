#include "wayin.h"
#include "cars.h"
#include "menu.h"
#include "world.h"

namespace chancla {

static bool isLeft(int seat) { return seat % 2 == 1; }

// Only where there is a real seat: the further ones can be outside, on the bonnet or the boot.
int WayIn::seatFor(const Now& n, const Vec& from, uint32_t taken, bool alsoUnknown) {
    const int seats = native<int>(Fact::CarSeats, n.carThing.model());
    static constexpr int orders[2][3] = {{2, 0, 1}, {1, 2, 0}};
    for (const int s : orders[(from - n.carThing.place()).dot(n.carThing.right()) < 0]) {
        if (s + 1 >= seats || taken >> s & 1) continue;
        if (s > 0) {
            const cars::Seat kind = cars::seatKind(n.car, s);
            if (kind == cars::Seat::Outside || (kind == cars::Seat::Unknown && !alsoUnknown)) continue;
        }
        if (native<bool>(Fact::CarSeatFree, n.car, s)) return s;
    }
    return -1;
}

void WayIn::begin(const Now& n, Handle who, int seat, float pace) {
    car_ = n.car, seat_ = seat, pace_ = pace, since_ = n.ms, next_ = 0, step_ = Step::Walks, goal_ = {};
    hasDoor_ = native<bool>(Fact::CarDoorClear, who, n.car, seat, 0, 0);
    native(Fact::TasksStop, who, 0, 0, 1, 1, 0);
}

void WayIn::put(const Now& n, Handle who) {
    native(Fact::TasksStop, who, 0, 0, 1, 1, 0);
    if (native<bool>(Fact::CarSeatFree, n.car, seat_)) native(Fact::SeatIn, who, n.car, seat_);
    step_ = Step::Put, next_ = n.ms + 1000;
}

void WayIn::frame(const Now& n, Handle who) {
    if (!since_) return;
    if (n.car != car_ || native<Handle>(Fact::CarOf, who, false)) return stop();
    if (step_ == Step::Put) return n.ms > next_ ? stop() : void(); // it did not work: from the beginning
    // Once they climb in, the seat may already count as taken: by themselves.
    if (step_ == Step::Walks && !native<bool>(Fact::CarSeatFree, n.car, seat_)) return native(Fact::TasksStop, who, 0, 0, 1, 1, 0), stop();
    if (native<bool>(Fact::IsPullingOut, who)) return report("way in: somebody was in the way of seat ", "", seat_), put(n, who);
    if (n.ms - since_ > 9000) return report("way in: it took too long, seat ", "", seat_), put(n, who);
    if (step_ == Step::GetsIn) return;

    // Around the vehicle, by the nearer end, when the door is on the other side.
    const Thing& car = n.carThing;
    const Vec low = car.low(), high = car.high(), d = placeOf(who) - car.place();
    const float side = isLeft(seat_) ? -1 : 1, out = high.x + 0.7f, x = d.dot(car.right()) * side, y = d.dot(car.forward());
    Vec own = {side * out, seat_ ? -0.6f : 0.3f, 0};
    const bool isBeside = x > high.x * 0.9f;
    if (!isBeside) {
        const bool isPast = y < low.y - 0.3f || y > high.y + 0.3f;
        own = {isPast ? side * out : -side * out, y > 0 ? high.y + 0.9f : low.y - 0.9f, 0};
    }
    const Vec to = car.world(own);
    if (isBeside && (to - placeOf(who)).flat() < 1.2f) {
        if (!hasDoor_) return report("way in: no free door at seat ", "", seat_), put(n, who);
        step_ = Step::GetsIn;
        native(Fact::CarEnter, who, n.car, -1, seat_, pace_, 1);
        return;
    }
    if (n.ms < next_ && (to - goal_).flat() < 0.8f) return;
    goal_ = to, next_ = n.ms + 1500;
    native(Fact::GoTo, who, to, pace_, 0);
}

}
