#include "aim.h"

namespace chancla {

Look lookNow(const Now& n) {
    Vec a = {at<float>(live(Fact::CameraAhead)), at<float>(live(Fact::CameraAhead) + 4), at<float>(live(Fact::CameraAhead) + 8)};
    if (!(a.size() > 0.9f && a.size() < 1.1f)) a = ahead(n.heading);
    return {native<Vec>(Fact::CameraPlace), a.unit()};
}

static float skipped(const Now& n, const Look& look) { return most(0.5f, (n.place - look.eye).dot(look.ahead)); }

Handle lookedAt(const Now& n, Kind kind, float reach) {
    const Look look = lookNow(n);
    const float skip = skipped(n, look);
    const auto isKind = [&](Handle h) {
        if (!exists(h) || h == n.player || h == n.car) return false;
        const Thing t = thingOf(h);
        return t && at<uint8_t>(t.address() + 0x30) == static_cast<uint8_t>(kind);
    };
    Vec where;
    Handle what = {};
    if (lineHits(look.eye + look.ahead * skip, look.eye + look.ahead * (skip + reach), 0x1f, n.mover(), where, &what) && isKind(what)) return what;
    Thing best;
    float least_ = 1;
    const Things all(kind);
    for (int i = 0; i < all.slots(); i++) {
        const Thing t = all[i];
        if (!t || t == n.body || t == n.carThing || (kind == Kind::Person && !t.isOut())) continue;
        const Vec d = t.place() - look.eye;
        const float along = d.dot(look.ahead);
        if (along < 1 || along > reach) continue;
        const float wide = kind == Kind::Person ? 0.9f : clamp((t.high() - t.low()).size() / 2, 0.5f, 4);
        const float off = (d - look.ahead * along).size() / (wide + along * 0.02f);
        if (off < least_) best = t, least_ = off;
    }
    const Handle h = best ? handleOf(best) : Handle{};
    return isKind(h) ? h : Handle{};
}

Vec lookedPlace(const Now& n, float reach, Handle ignore) {
    const Look look = lookNow(n);
    const float skip = skipped(n, look);
    const Vec from = look.eye + look.ahead * skip, to = look.eye + look.ahead * (skip + reach);
    Vec where;
    return lineHits(from, to, 1, ignore, where) ? where : to;
}

}
