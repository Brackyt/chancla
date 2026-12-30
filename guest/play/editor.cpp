// The things we put down: chosen, moved, turned, copied, and kept as a whole.
#include "aim.h"
#include "cast.h"
#include "catalog.h"

namespace chancla {

int cast::objectsStay = 1, cast::carry, cast::moveStep = 2, cast::turnStep = 2, cast::buildHere;
constexpr const char* const cast::moveSteps[] = {"1 cm", "10 cm", "50 cm", "2 m", "10 m"};
constexpr const char* const cast::turnSteps[] = {"1 deg", "5 deg", "15 deg", "45 deg", "90 deg"};
constexpr const char* const cast::buildPlaces[] = {"Where it was", "In front of me"};

namespace {

using namespace cast;

constexpr int mostPieces = 120;
constexpr float steps[] = {0.01f, 0.1f, 0.5f, 2, 10}, turns[] = {1, 5, 15, 45, 90};
struct Piece {
    Handle h;
    uint64_t model;
    Vec angles; // pitch, roll, heading
    bool isHeld, isSolid;
};
constinit Piece pieces[mostPieces] = {};
int count, chosen = -1;
uint64_t shownUntil;

// What a thing has to become when it arrives.
struct Wanted {
    Vec place, angles;
    bool isHeld, isSolid, isExact;
};
constinit Wanted wanted[40] = {};
int nextWanted;

// A kept one on its way back.
int building = -1, built;
Vec buildFrom, buildTo;
float buildTurn;

void forget(int i) {
    for (; i + 1 < count; i++) pieces[i] = pieces[i + 1];
    count--;
    if (chosen >= count) chosen = count - 1;
}
void forgetLost() {
    for (int i = 0; i < count; i++)
        if (!exists(pieces[i].h)) forget(i--);
}
void drop(int i) { remove(pieces[i].h), forget(i); }
const char* nameOf(uint64_t model) {
    const int row = objects.find(model);
    return row < 0 ? "Something" : objects.name(row);
}
int current() { return chosen < 0 || chosen >= count ? count - 1 : chosen; }
Piece* now() {
    forgetLost();
    shownUntil = nowMs() + 6000;
    if (count && chosen < 0) chosen = count - 1;
    return count ? &pieces[chosen] : (say("Objects", "put one down first"), nullptr);
}

void stand(Piece& p, const Vec& to) {
    setPlace(p.h, to);
    turn(p.h, p.angles, {});
    hold(p.h, p.isHeld);
}

void arrived(Handle h, int tag) {
    if (!h) return void(building = -1); // the maker has told why
    if (count == mostPieces) {
        remove(h), building = -1;
        return say("Objects", "120 are the most");
    }
    const Wanted& w = wanted[tag];
    Piece& p = pieces[count];
    p = {h, thingOf(h).model(), w.isExact ? w.angles : native<Vec>(Fact::Rotation, h, 2), w.isHeld, w.isSolid};
    chosen = count++;
    if (!p.isSolid) native(Fact::Collision, h, false, false, false);
    if (w.isExact) stand(p, w.place);
    else if (p.isHeld) hold(h, true);
    if (building < 0) shownUntil = nowMs() + 4000, say(nameOf(p.model), count, " in the world");
}
bool order(uint64_t model, const Wanted& w) {
    if (count + maker::waiting() >= mostPieces) return say("Objects", "120 are the most"), false;
    const int tag = nextWanted;
    if (!maker::add({.kind = Kind::Object, .model = model, .place = w.place, .heading = w.angles.z, .tag = tag, .done = arrived})) return say("Objects", maker::lastProblem()), false;
    nextWanted = (nextWanted + 1) % size(wanted), wanted[tag] = w;
    return true;
}

Vec turnedBy(const Vec& v, float a) { return {v.x * cosine(a) - v.y * sine(a), v.x * sine(a) + v.y * cosine(a), v.z}; }

void goOnBuilding() {
    const Build& b = saved().build[building];
    while (built < static_cast<int>(b.count) && maker::waiting() < 10) {
        const SavedThing& t = b.thing[built];
        Wanted w = {{t.x, t.y, t.z}, {t.pitch, t.roll, t.heading}, (t.flags & 1) != 0, (t.flags & 2) != 0, true};
        w.place = buildTo + turnedBy(w.place - buildFrom, buildTurn);
        w.angles.z = turned(w.angles.z + buildTurn);
        if (!w.place.isSane() || !order(t.model, w)) return void(building = -1);
        built++;
    }
    if (built >= static_cast<int>(b.count) && !maker::waiting()) building = -1, say("Build", "complete");
}

void frame(const Now& n) {
    if (building >= 0) goOnBuilding();
    if (carry && !count) carry = 0;
    if (carry && !n.isDead && !n.inScene) {
        if (chosen < 0) chosen = count - 1;
        Piece& p = pieces[chosen];
        if (!exists(p.h)) return forgetLost();
        const Thing t = thingOf(p.h);
        const float reach = most(12.0f, (t.high() - t.low()).size() + 5);
        const Vec to = lookedPlace(n, reach, p.h) - Vec{0, 0, least(t.low().z, 0.0f)};
        if ((to - placeOf(p.h)).size() > 0.02f && to.isSane()) stand(p, to);
        shownUntil = n.ms + 500;
    }
    if (n.ms < shownUntil && count && chosen >= 0 && exists(pieces[chosen].h))
        native(Fact::LightNow, placeOf(pieces[chosen].h) + Vec{0, 0, 1.5f}, 255, 150, 40, 5.0f, 9.0f);
}

bool stop() {
    carry = 0, building = -1;
    maker::cancel(arrived);
    for (int i = 0; i < 16 && count; i++) drop(count - 1);
    return count == 0;
}

}

const Power editorPower = {"Objects", [] { return count > 0 || building >= 0; }, frame, stop};

void cast::useObject(int row) {
    const Now& n = powers::now();
    const float far = objects.rows[row].group == 0 ? 11 : 5;
    Vec to = n.place + ahead(n.heading) * (n.car ? far + 5 : far);
    float ground;
    to.z = surfaceBelow(to + Vec{0, 0, 3}, ground) ? ground : n.place.z - 1;
    forgetLost();
    if (order(objects.rows[row].key, {to, {0, 0, n.heading}, objectsStay != 0, true, false})) say(objects.name(row), "coming");
}
void cast::removeObjects() {
    say("Objects", count, " taken away");
    carry = 0, building = -1;
    maker::cancel(arrived);
    while (count) drop(count - 1);
}
void cast::removeLastObject() {
    forgetLost();
    if (count) drop(count - 1);
    say("Objects", count, " left");
}

void cast::spinThing(int, int by) {
    if (now()) carry = 0, chosen = (chosen + by + count) % count;
}
void cast::tellThing(int, Text& out) {
    if (!count) return void(out << "none yet");
    const int i = current();
    out << nameOf(pieces[i].model) << ", " << i + 1 << " of " << count;
}
void cast::chooseThing() {
    if (!now()) return;
    const Now& n = powers::now();
    const Handle h = lookedAt(n, Kind::Object);
    for (int i = 0; i < count; i++)
        if (h && pieces[i].h == h) return carry = 0, chosen = i, say(nameOf(pieces[i].model), "chosen");
    say("Objects", h ? "that one is not yours. You can copy it" : "look at one of yours");
}
void cast::copyLooked() {
    const Now& n = powers::now();
    forgetLost();
    const Handle h = lookedAt(n, Kind::Object);
    if (!h) return say("Copy", "look at a thing. Walls and streets are none");
    const Thing t = thingOf(h);
    const Vec angles = native<Vec>(Fact::Rotation, h, 2);
    Vec to = n.place + ahead(n.heading) * (2 + (t.high() - t.low()).size() / 2);
    to.z = t.place().z;
    if (order(t.model(), {to, angles, true, true, true})) say(nameOf(t.model()), "coming");
}
void cast::moveThing(int way, int by) {
    Piece* const p = now();
    if (!p) return;
    const auto to = static_cast<float>(by);
    if (way >= turnBy) {
        float& angle = way == turnBy ? p->angles.z : way == tiltBy ? p->angles.x : p->angles.y;
        angle = turned(angle + (way == turnBy ? -to : to) * turns[turnStep] * pi / 180);
        return stand(*p, placeOf(p->h));
    }
    carry = 0;
    // As the player sees it: left is left of the picture.
    const Vec look = lookNow(powers::now()).ahead, flat = Vec{look.x, look.y, 0}.unit(), right = {flat.y, -flat.x, 0};
    const Vec at = placeOf(p->h) + (way == leftRight ? right : way == nearFar ? flat : Vec{0, 0, 1}) * (to * steps[moveStep]);
    if (at.isSane()) stand(*p, at);
}
void cast::tellMove(int way, Text& out) {
    if (!count) return void(out << "-");
    const Piece& p = pieces[current()];
    if (way < turnBy) return void(out << moveSteps[moveStep]);
    const float angle = way == turnBy ? p.angles.z : way == tiltBy ? p.angles.x : p.angles.y;
    out << static_cast<int>(angle * 180 / pi + (angle < 0 ? -0.5f : 0.5f)) << " deg";
}
void cast::onGround() {
    Piece* const p = now();
    if (!p) return;
    carry = 0;
    const Vec at = placeOf(p->h);
    // Its lowest corner, however it is turned.
    const Thing t = thingOf(p->h);
    float lowest = 1000;
    for (int i = 0; i < 8; i++)
        lowest = least(lowest, t.world({i & 1 ? t.low().x : t.high().x, i & 2 ? t.low().y : t.high().y, i & 4 ? t.low().z : t.high().z}).z);
    Vec hit;
    if (!lineHits(at + Vec{0, 0, 1.5f}, at - Vec{0, 0, 80}, 1, p->h, hit)) return say("On the ground", "no ground below it");
    stand(*p, at + Vec{0, 0, hit.z - lowest});
    say(nameOf(p->model), "on the ground");
}
void cast::upright() {
    if (Piece* const p = now()) p->angles.x = p->angles.y = 0, stand(*p, placeOf(p->h)), say(nameOf(p->model), "straight");
}
void cast::copyThing() {
    const Piece* const p = now();
    if (!p) return;
    const Thing t = thingOf(p->h);
    // Right beside it, so that a row of them has no gaps.
    const Vec to = t.place() + t.right() * most(0.2f, t.high().x - t.low().x);
    if (order(p->model, {to, p->angles, p->isHeld, p->isSolid, true})) say(nameOf(p->model), "one more beside it");
}
void cast::removeThing() {
    if (!now()) return;
    carry = 0;
    say(nameOf(pieces[chosen].model), "gone");
    drop(chosen);
}
void cast::spinHeld(int, int) {
    Piece* const p = now();
    if (!p) return;
    p->isHeld = !p->isHeld, hold(p->h, p->isHeld);
    if (!p->isHeld) native(Fact::Wake, p->h);
}
void cast::tellHeld(int, Text& out) { out << (!count ? "-" : pieces[current()].isHeld ? "On" : "Off"); }
void cast::spinSolid(int, int) {
    if (Piece* const p = now()) p->isSolid = !p->isSolid, native(Fact::Collision, p->h, p->isSolid, p->isSolid, false);
}
void cast::tellSolid(int, Text& out) { out << (!count ? "-" : pieces[current()].isSolid ? "On" : "Off"); }

// ---------------------------------------------------------------- kept on the disk
void cast::keepBuild(int slot) {
    forgetLost();
    if (building >= 0) return say("Build", "one moment");
    if (!count) return say("Build", "put things down first");
    const Saving saving;
    Build& b = saved().build[slot];
    b.count = 0;
    for (int i = 0; i < count && b.count < Build::most; i++) {
        const Vec at = placeOf(pieces[i].h), a = pieces[i].isHeld ? pieces[i].angles : native<Vec>(Fact::Rotation, pieces[i].h, 2);
        b.thing[b.count++] = {pieces[i].model, at.x, at.y, at.z, a.x, a.y, a.z, (pieces[i].isHeld ? 1u : 0u) | (pieces[i].isSolid ? 2u : 0u)};
    }
    say("Build", static_cast<int64_t>(b.count), count > Build::most ? " things kept, more do not fit" : " things kept");
}
void cast::useBuild(int slot) {
    const Build& b = saved().build[slot];
    if (!b.count) return keepBuild(slot);
    if (building >= 0) return say("Build", "one moment");
    forgetLost();
    if (count + static_cast<int>(b.count) > mostPieces) return say("Build", "too many things, remove some first");
    const Now& n = powers::now();
    buildFrom = {b.thing[0].x, b.thing[0].y, b.thing[0].z}, buildTo = buildFrom, buildTurn = 0;
    if (buildHere) {
        // The first thing comes to stand ahead of the player, everything else around it as before.
        buildTurn = turned(n.heading - b.thing[0].heading);
        buildTo = n.place + ahead(n.heading) * (n.car ? 16.0f : 9.0f);
        float ground, below = 1000;
        for (uint32_t i = 0; i < b.count; i++) below = least(below, b.thing[i].z);
        buildTo.z = (surfaceBelow(buildTo + Vec{0, 0, 3}, ground) ? ground : n.place.z - 1) + b.thing[0].z - below;
    } else if ((buildFrom - n.place).size() > 250) {
        return say("Build", static_cast<int64_t>((buildFrom - n.place).size()), " m away. Go there, or choose In front of me");
    }
    building = slot, built = 0, carry = 0;
    say("Build", "coming");
}
void cast::tellBuild(int slot, Text& out) {
    const Build& b = saved().build[slot];
    b.count ? out << static_cast<int64_t>(b.count) << " things" : out << "Free";
}

constexpr Catalog objects = {"All objects", tables::objectRows, size(tables::objectRows), tables::objectGroups, size(tables::objectGroups), tables::objectMakes, 0, Icon::Box, 3,
                             "Put it down", cast::useObject};

}
