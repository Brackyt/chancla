// The first small ramp is looked at from above, with straight lines, so that the edges of all of them meet.
#include "slab.h"

#include "menu.h"

namespace chancla {

namespace {

constexpr uint64_t model = 0x450344a2bc79a5e2; // prop_am_racing_ramp_papa_3x5_20deg_01a, the one of the ramp car
Slab slab_ = {-2.5f, 0, 5.3f, 0.35f, 0, 3, false};
bool isGuessed, isMeasured;

void guess(const Thing& t) {
    const Vec low = t.low(), high = t.high();
    const float far = most(high.y - low.y, 1.0f), up = clamp(high.z - low.z, 0.1f, far);
    slab_ = {low.y, low.z, root(far * far + up * up), angleOf(far, up), (low.x + high.x) / 2, clamp(high.x - low.x, 1, 12), false};
    isGuessed = true;
}

}

const Slab& slab() { return slab_; }

void Track::put(int i) const {
    const Plate p = plateOf_(i);
    const float s = sine(slab_.slope), c = cosine(slab_.slope), way = slab_.isTurned ? -1 : 1;
    const Vec forward = (p.along * c - p.normal * s) * way, top = p.along * s + p.normal * c, right = forward.cross(top);
    hold(piece_[i], true);
    setPlace(piece_[i], p.low - right * slab_.middle - forward * slab_.low - top * slab_.height);
    turn(piece_[i], anglesOf(forward, top), {});
}
void Track::putAll() const {
    layOut_();
    for (int i = 0; i < count_; i++)
        if (exists(piece_[i])) put(i);
}

bool Track::canBuild() const {
    if (isClearing_) return say(name_, "one moment"), false;
    if (count_ && here_ < count_) return say(name_, "still being built"), false;
    return true;
}

void Track::build(int count) {
    count_ = least(count, most);
    report(name_, ": length of the list of things: ", Things(Kind::Object).slots());
    for (Handle& h : piece_)
        if (h && (&h - piece_ >= count_ || !exists(h))) remove(h), h = {};
    putAll();
    ordered_ = looks_ = here_ = 0;
    for (int i = 0; i < count_; i++) here_ += static_cast<bool>(piece_[i]);
}

void Track::add(Handle h, int i) {
    if (!h) return away(); // the reason is on the screen already
    if (i >= count_ || piece_[i] || isClearing_) return remove(h);
    piece_[i] = h;
    if (!isGuessed) guess(thingOf(h)), layOut_();
    put(i);
    if (++here_ == count_) say(name_, "ready. Go!");
}

// How high its surface really is at both ends.
void Track::measure(const Now& n) {
    if (isMeasured || !piece_[0] || looks_ > 15 || n.ms < lookAt_ || !exists(piece_[0])) return;
    lookAt_ = n.ms + 100, looks_++;
    const Thing t = thingOf(piece_[0]);
    const Vec low = t.low(), high = t.high();
    const float middle = (low.x + high.x) / 2;
    const auto look = [&](float y, Vec& own) {
        Vec hit;
        Handle what;
        if (!lineHits(t.world({middle, y, high.z + 3}), t.world({middle, y, low.z - 0.3f}), 0x13, n.mover(), hit, &what) || !what || thingOf(what) != t) return false;
        const Vec d = hit - t.place();
        own = {0, d.dot(t.forward()), d.dot(t.up())};
        return true;
    };
    Vec a, b;
    if (!look(low.y + 0.5f, a) || !look(high.y - 0.5f, b) || b.y - a.y < 1) {
        if (looks_ > 15) report("huge ramp: a line from above does not find it");
        return;
    }
    isMeasured = true;
    const float rise = (b.z - a.z) / (b.y - a.y);
    report("huge ramp: rises, cm in each metre: ", "", static_cast<int64_t>(rise * 100));
    if (size(rise) < 0.05f) return; // not what it should be: the guess is better
    slab_.isTurned = rise < 0, slab_.low = rise < 0 ? high.y : low.y, slab_.height = a.z + (slab_.low - a.y) * rise;
    slab_.slope = angleOf(1, size(rise)), slab_.length = (high.y - low.y) / cosine(slab_.slope);
    putAll();
}

void Track::frame(const Now& n) {
    if (isClearing_) return void(clear());
    // A few at once, so that others may bring something too.
    while (ordered_ < count_ && maker::waiting() < 12) {
        const int i = ordered_;
        const Plate p = plateOf_(i);
        if (!piece_[i] && !maker::add({.kind = Kind::Object, .model = model, .place = p.low, .heading = headingOf(p.along), .tag = i, .done = came_})) {
            say(name_, maker::lastProblem());
            return away();
        }
        ordered_++;
    }
    measure(n);
}

bool Track::clear() {
    maker::cancel(came_);
    count_ = ordered_ = here_ = 0;
    int left = 6;
    for (Handle& h : piece_)
        if (h && left-- > 0) remove(h), h = {};
    isClearing_ = false;
    for (const Handle h : piece_) isClearing_ = isClearing_ || h;
    return !isClearing_;
}

void Track::passes(Handle car, bool on) const {
    if (on && !exists(car)) return;
    for (const Handle h : piece_)
        if (exists(h)) on ? native(Fact::PassThrough, h, car, false) : native(Fact::PassEnd, h);
}

}
