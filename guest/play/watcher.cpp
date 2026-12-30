// How the game's own driver gets away. While the other one of the two drives the player, and while our autopilot does, this
// writes into the log what the vehicle was told and what it does with that. It only reads.
#include "cars.h"
#include "menu.h"

namespace chancla {

namespace {

// What a vehicle was told: the order itself, and what that is made of further down.
struct Orders {
    struct One { uint64_t place; uint32_t kind; } one[6];
    int count = 0;
    explicit Orders(Thing car) {
        const uint64_t mind = car ? routine<uint64_t(uint32_t)>(Fact::CarMind)(car.id()) : 0, tree = isPointer(mind) ? at<uint64_t>(mind + 0x78) : 0;
        if (!isPointer(tree)) return;
        const uint32_t slot = at<uint32_t>(tree + 0x10);
        for (uint64_t task = slot < 8 ? at<uint64_t>(tree + 0x20 + 8ull * slot) : 0; isPointer(task) && count < size(one); task = at<uint64_t>(task + 0x20)) {
            const uint32_t kind = at<uint32_t>(task + 0xd0) & 0x7ff;
            if (kind < 0x1c0 || kind > 0x240) return; // nothing about driving
            one[count++] = {task, kind};
            if (at<int>(task + 0x68) <= 0) return;
        }
    }
};

class Watcher {
public:
    void frame(const Now& n) {
        if (n.ms < next_) return;
        next_ = n.ms + 250;
        const bool isOurs = n.isDriving;
        const int stars = native<int>(Fact::WantedLevel, n.player);
        const Orders told(n.carThing);
        if (!told.count) return;
        who_ = isOurs ? "we drive: " : "they drive: ";
        if (!isOurs && stars) {
            if (!chaseFrom_) chaseFrom_ = n.ms, say("Autopilot", "watching how they drive");
        } else if (chaseFrom_) {
            if (n.ms - chaseFrom_ > 20000) say("Autopilot", "seen, it is in the log");
            chaseFrom_ = 0;
        }
        if (lines_ > 6000) return;
        if (n.ms >= nextOrder_) nextOrder_ = n.ms + 1000, orders(told); // the speed in them may change all the time
        if (whole_) return rest(told);
        if (isOurs || stars) move(n, stars);
    }
    void forget() { chaseFrom_ = 0, whole_ = 0, known_ = 0; }

private:
    void put(const Text& t) { report(who_, t.c_str()), lines_++; }

    // Each order when it is new or another one: its kind, mode, style and highest speed.
    void orders(const Orders& told) {
        static constexpr uint32_t numbers[] = {0xd0, 0x248, 0x140, 0x1d4};
        uint32_t now = static_cast<uint32_t>(told.count) + 1;
        for (int i = 0; i < told.count; i++)
            for (const uint32_t place : numbers) now = (now ^ at<uint32_t>(told.one[i].place + place)) * 16777619;
        if (now == known_) return;
        known_ = now;
        for (int i = 0; i < told.count; i++) {
            const uint64_t p = told.one[i].place;
            const float speed = at<float>(p + 0x1d4);
            char room[100];
            Text t(room);
            t << "order " << i << " kind ", t.hex(told.one[i].kind), t << " mode " << at<int>(p + 0x248) << " style ", t.hex(at<uint32_t>(p + 0x140)), t << " most ";
            speed > -1 && speed < 1000 ? t.tenths(speed) : t << "?";
            put(t);
            const uint32_t bit = 1u << (told.one[i].kind & 31);
            if (!(seen_[chaseFrom_ != 0] & bit) && !whole_) seen_[chaseFrom_ != 0] |= bit, whole_ = told.one[i].kind, part_ = 0;
        }
    }
    // All numbers of one kind of order, a few lines at a time: the log holds only so many at once.
    void rest(const Orders& told) {
        constexpr int first = 0x100, last = 0x280, perLine = 8;
        const Orders::One* one = nullptr;
        for (int i = 0; i < told.count; i++)
            if (told.one[i].kind == whole_) one = &told.one[i];
        for (int k = 0; one && k < 4 && first + part_ * 4 * perLine < last; k++, part_++) {
            const int from = first + part_ * 4 * perLine;
            char room[110];
            Text t(room);
            t << "in ", t.hex(whole_), t << " at ", t.hex(static_cast<uint64_t>(from)), t << ":";
            for (int i = 0; i < perLine; i++) t << ' ', t.hex(at<uint32_t>(one->place + static_cast<uint64_t>(from + 4 * i)), 8);
            put(t);
        }
        if (!one || first + part_ * 4 * perLine >= last) whole_ = 0;
    }
    // Twice a second: how fast, how it turns, and the vehicle that is in the way.
    void move(const Now& n, int stars) {
        if (n.ms < nextMove_) return;
        nextMove_ = n.ms + 500;
        const Vec ahead = n.carThing.forward();
        const float turn = turned(n.heading - heading_) * 180 / pi;
        heading_ = n.heading;
        char room[110];
        Text t(room);
        t << "stars " << stars << " speed ", t.tenths(n.velocity.dot(ahead)), t << " turned ", t.tenths(turn);
        Near near[6];
        const int found = nearest(Kind::Car, n.place + ahead * 22, 26, near, size(near), [&](Thing o) { return o != n.carThing; });
        float closest = 1e9f, side = 0, its = 0;
        for (int i = 0; i < found; i++) {
            const Vec to = near[i].place - n.place;
            const float far = to.dot(ahead), beside = ahead.x * to.y - ahead.y * to.x;
            if (far < 2 || far > closest || size(beside) > 4 || size(to.z) > 4) continue;
            const Handle h = handleOf(near[i].thing);
            if (h) closest = far, side = beside, its = velocityOf(h).dot(ahead);
        }
        if (closest < 1e8f) t << " ahead ", t.tenths(closest), t << " side ", t.tenths(side), t << " its speed ", t.tenths(its);
        put(t);
    }

    const char* who_ = "";
    uint64_t next_ = 0, nextOrder_ = 0, nextMove_ = 0, chaseFrom_ = 0;
    uint32_t known_ = 0, whole_ = 0, seen_[2] = {}; // without stars, with them
    int part_ = 0, lines_ = 0;
    float heading_ = 0;
};
constinit Watcher watcher = {};

bool isDriven() {
    const Now& n = powers::now();
    return n.car && known(Fact::CarMind) && (!n.isDriving || cars::isAutopilot());
}

}

const Power watcherPower = {"Watching a driver", isDriven, [](const Now& n) { isDriven() ? watcher.frame(n) : watcher.forget(); }, [] { return true; }};

}
