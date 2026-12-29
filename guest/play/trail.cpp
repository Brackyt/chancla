#include "trail.h"

namespace chancla {

void Trail::remember(const Vec& at, float lean, bool isBack, const Vec& forward) {
    if (isBack) {
        while (points_ > 2 && (point(0) - at).dot(forward) > 0) newest_ = (newest_ - 1 + most) % most, points_--;
        return;
    }
    const float far = points_ ? (at - point(0)).size() : 0;
    if (points_ && far < step) return;
    const float along = points_ ? point(0).w + far : 0;
    newest_ = (newest_ + 1) % most, points_ = least(points_ + 1, most);
    way_[newest_] = at, way_[newest_].w = along, leaning_[newest_] = lean;
    if (along < 8192) return;
    for (Vec& p : way_) p.w -= 4096; // small numbers are finer
}

Vec Trail::Reader::between(const Vec& a, float leanA, float alongA, int k, float want, float* lean) const {
    const Vec& b = trail_.point(k);
    const float part = alongA - b.w > 0.001f ? (alongA - want) / (alongA - b.w) : 0;
    if (lean) *lean = mix(leanA, trail_.leanAt(k), part);
    return mix(a, b, part);
}

Vec Trail::Reader::at(float behind, float* lean) {
    const float want = head_ - behind;
    if (want >= trail_.point(0).w) return between(now_, lean_, head_, 0, want, lean);
    if (trail_.point(k_).w < want) k_ = 0;
    while (k_ + 1 < trail_.points_ && trail_.point(k_ + 1).w > want) k_++;
    if (k_ + 1 < trail_.points_) return between(trail_.point(k_), trail_.leanAt(k_), trail_.point(k_).w, k_ + 1, want, lean);
    // Before the beginning: straight on.
    const Vec last = trail_.point(trail_.points_ - 1), d = trail_.points_ > 1 ? trail_.point(trail_.points_ - 2) - last : forward_;
    if (lean) *lean = 0;
    return last - (d.size() > 0.1f ? d.unit() : forward_) * (last.w - want);
}

void lead(const Now& n, Wagon& w, const Thing& t, Trail::Reader& path, float speed, uint64_t joining) {
    constexpr float axle = 1.4f; // from the middle of a vehicle to its axles
    float lean;
    const Vec front = path.at(w.behind - axle), road = path.at(w.behind, &lean), back = path.at(w.behind + axle), along = front - back;
    const Vec to_ = along.size() > 0.5f ? along.unit() : n.carThing.forward();
    const Vec angles = {angleOf(to_.flat(), to_.z), lean, headingOf(to_)};
    const Vec flat = ahead(angles.z);
    Vec to = road + Vec{-flat.x * to_.z, -flat.y * to_.z, to_.flat()} * -t.low().z;
    const float part = ease(static_cast<float>(n.ms - w.joinedAt) / static_cast<float>(joining));
    const Vec now = native<Vec>(Fact::Rotation, w.car, 2);
    if (part < 1) { // on its way into the row
        to = mix(w.from, to, part);
        setPlace(w.car, to);
        const auto towards = [&](float a, float b) { return a + turned(b - a) * part; };
        return turn(w.car, {towards(w.fromTurn.x, angles.x), towards(w.fromTurn.y, angles.y), towards(w.fromTurn.z, angles.z)}, to_ * speed);
    }
    const Vec off = to - t.place();
    if (off.size() > 1) setPlace(w.car, to);
    const Vec v = to_ * speed + (off.size() > 1 ? Vec{} : off * 8);
    const float wrong = most(size(turned(angles.z - now.z)), most(size(turned(angles.x - now.x)), size(turned(angles.y - now.y))));
    wrong > 0.015f ? turn(w.car, angles, v) : setVelocity(w.car, v);
}

void protect(Handle h, bool on) {
    native(Fact::SetInvincible, h, on), native(Fact::CarDents, h, !on), native(Fact::CarBreak, h, !on), native(Fact::CarTyresBurst, h, !on);
}

}
