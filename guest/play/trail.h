// The way that a vehicle drove, and others that are led along it: for the snake and the convoy.
#pragma once
#include "powers.h"

namespace chancla {

class Trail {
public:
    static constexpr float step = 0.6f;

    void clear() { points_ = 0; }
    int points() const { return points_; }
    const Vec& last() const { return point(0); } // the newest
    float length() const { return points_ ? point(0).w - point(points_ - 1).w : 0; }
    // Going back takes the way up again, so that whatever follows backs up on it too.
    void remember(const Vec& at, float lean, bool isBack, const Vec& forward);

    // Where the way was at a distance behind. The answers are asked for from the front to the back, so it goes on from the last one.
    class Reader {
    public:
        Reader(const Trail& trail, const Vec& now, float lean, const Vec& forward)
            : trail_(trail), now_(now), forward_(forward), lean_(lean), head_(trail.point(0).w + (now - trail.point(0)).size()) {}
        Vec at(float behind, float* lean = nullptr);

    private:
        Vec between(const Vec& a, float leanA, float alongA, int k, float want, float* lean) const;
        const Trail& trail_;
        Vec now_, forward_;
        float lean_, head_;
        int k_ = 0;
    };

private:
    static constexpr int most = 1024;
    const Vec& point(int back) const { return way_[(newest_ - back + 2 * most) % most]; }
    float leanAt(int back) const { return leaning_[(newest_ - back + 2 * most) % most]; }

    // On the road under the vehicle. `w` is how far it was from the beginning.
    Vec way_[most] = {};
    float leaning_[most] = {}; // to the side, at each of these points
    int newest_ = 0, points_ = 0;
};

// A vehicle that is led along a trail.
struct Wagon {
    Handle car;
    float behind;       // the leader, along the way
    Vec from, fromTurn; // where it was when it joined
    uint64_t joinedAt;
};
// It is still a real vehicle that bumps into others. It gets the speed that keeps it on the way, and is turned along it.
void lead(const Now& n, Wagon& w, const Thing& t, Trail::Reader& path, float speed, uint64_t joining);
// Nothing that happens on the way may break it.
void protect(Handle car, bool on);

}
