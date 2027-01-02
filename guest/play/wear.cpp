// Any thing of the game, worn: on the head, on the back, in the hand. It hangs on a bone, so it moves as the body does. Which way
// the axes of a bone look is nowhere written, so it is measured: the game says where a place beside the bone is in the world.
#include "aim.h"
#include "cast.h"
#include "catalog.h"
#include "world.h"

namespace chancla {

int cast::wearSpot;
constexpr const char* const cast::spotNames[] = {"On the head", "Over the head", "On the back", "On the chest", "Around the waist", "Right hand", "Left hand"};

namespace {

using namespace cast;

enum Spot : int { onHead, overHead, onBack, onChest, waist, rightHand, leftHand, spots };
constexpr int mostWorn = 10;
constexpr const char* name = "Wear anything";

// Everything here is as the body sees it: x to its right, y ahead, z up.
struct Place {
    uint32_t bone; // the game knows them by the number of their name
    Vec beside;    // where it is on somebody who stands, from the middle of the body
    Vec at;        // from there
};
constexpr uint32_t head = joaat("SKEL_Head"), chest = joaat("SKEL_Spine4");
constexpr Place places_[] = {
    {head, {0, 0.03f, 0.66f}, {0, 0.02f, 0.17f}},   // the crown
    {head, {0, 0.03f, 0.66f}, {0, 0.03f, 0.07f}},   // the middle of the head
    {chest, {0, 0, 0.35f}, {0, -0.13f, 0.02f}},     // between the shoulders
    {chest, {0, 0, 0.35f}, {0, 0.15f, 0}},
    {joaat("SKEL_Pelvis"), {0, 0, 0}, {0, 0, 0.05f}},
    {joaat("SKEL_R_Hand"), {0.3f, 0.05f, -0.1f}, {0, 0.03f, -0.08f}},
    {joaat("SKEL_L_Hand"), {-0.3f, 0.05f, -0.1f}, {0, 0.03f, -0.08f}},
};
static_assert(size(places_) == spots && size(spotNames) == spots);

struct Axes { // of the body, in those of the bone
    bool isMeasured;
    int bone; // -1: the body itself
    Vec right, forward, up;
    Vec off; // from the bone to where the thing is meant to be, as the body sees it
};
constinit Axes axes[spots] = {};

struct Worn {
    Handle h;
    uint64_t model;
    int spot, ticket;
    Vec off, turned; // by the player. turned: tilt, lean, turn
    bool stands;     // as it stands on the ground, also where others are laid along the body
    int lost;        // how often it had to come again
};
constinit Worn worn[mostWorn] = {};
int count, chosen = -1, tickets;
Handle wearer;
uint64_t nextAt;
bool isHiding;

float part(const Vec& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
Vec one(int i) { return {i == 0 ? 1.0f : 0, i == 1 ? 1.0f : 0, i == 2 ? 1.0f : 0}; }

// The axis that points there the most, and not the one that is taken.
int nearestAxis(const Vec& v, int taken) {
    int best = -1;
    for (int i = 0; i < 3; i++)
        if (i != taken && (best < 0 || size(part(v, i)) > size(part(v, best)))) best = i;
    return best;
}

const Axes& axesOf(const Now& n, int spot) {
    Axes& a = axes[spot];
    if (a.isMeasured) return a;
    const Place& p = places_[spot];
    a = {true, -1, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, p.beside};
    const auto at = [&](const Vec& off) { return native<Vec>(Fact::BonePlace, n.player, p.bone, off); };
    const Vec middle = at({}), d = middle - n.place;
    const int index = have<Fact::BoneIndex, Fact::BonePlace>() ? native<int>(Fact::BoneIndex, n.player, p.bone) : -1;
    const Vec bone[] = {at(one(0)) - middle, at(one(1)) - middle, at(one(2)) - middle};
    bool isGood = index >= 0 && d.size() < 1.4f && (spot == waist || d.size() > 0.05f);
    for (const Vec& b : bone) isGood = isGood && size(b.size() - 1) < 0.1f;
    if (isGood) {
        const auto own = [&](const Vec& v) { return Vec{v.dot(bone[0]), v.dot(bone[1]), v.dot(bone[2])}; };
        const Vec ahead = n.body.forward().unit(), above = n.body.up().unit(), right = ahead.cross(above);
        // An arm is hardly ever straight down, so for a hand up is where its elbow is.
        const bool isHand = spot == rightHand || spot == leftHand;
        const Vec arm = isHand ? native<Vec>(Fact::BonePlace, n.player, joaat(spot == rightHand ? "SKEL_R_Forearm" : "SKEL_L_Forearm"), Vec{}) - middle : Vec{};
        const Vec up = own(arm.size() > 0.1f && arm.size() < 0.5f ? arm.unit() : above), forward = own(ahead);
        // Bodies are not all the same, and nobody says how high a bone is. Bent over it says nothing, then the bone itself it is.
        const Vec rest = p.beside - Vec{d.dot(right), d.dot(ahead), d.dot(above)};
        a.off = !isHand && rest.size() < 0.2f ? rest : Vec{};
        const int u = nearestAxis(up, -1), f = nearestAxis(forward, u);
        a.up = one(u) * (part(up, u) < 0 ? -1.0f : 1.0f), a.forward = one(f) * (part(forward, f) < 0 ? -1.0f : 1.0f), a.right = a.forward.cross(a.up), a.bone = index;
    }
    char room[90];
    Text t(room);
    t << spotNames[spot] << ", bone " << index << (isGood ? ", good, up " : ", not used, up ") << static_cast<int>(a.up.x) << " " << static_cast<int>(a.up.y) << " " << static_cast<int>(a.up.z) << ", above the middle in cm "
      << static_cast<int>(d.z * 100);
    report("wear: ", t.c_str());
    if (n.car || !isGood) a.isMeasured = false; // sitting, the arms and the back are somewhere else: once more on foot
    return a;
}

Vec spun(const Vec& v, const Vec& about, float angle) {
    return v * cosine(angle) + about.cross(v) * sine(angle) + about * (about.dot(v) * (1 - cosine(angle)));
}

// The front of a thing is at the lower end of its y, the one of a body at the upper end: as it is made, it would look back.
// On the back its longest side goes up and its front away from the body, in the hand the longest side ahead and the front outward.
void lay(const Worn& w, const Vec& wide, Vec (&own)[3]) {
    own[0] = {-1, 0, 0}, own[1] = {0, -1, 0}, own[2] = {0, 0, 1};
    if (w.stands || w.spot == onHead || w.spot == overHead || w.spot == waist) return;
    int longest = 0, thinnest = 0;
    for (int i = 1; i < 3; i++) {
        if (part(wide, i) > part(wide, longest)) longest = i;
        if (part(wide, i) <= part(wide, thinnest)) thinnest = i;
    }
    if (longest == thinnest) return;
    const bool isHand = w.spot == rightHand || w.spot == leftHand;
    own[longest] = isHand ? Vec{0, longest == 1 ? -1.0f : 1.0f, 0} : Vec{0, 0, 1};
    own[thinnest] = isHand ? Vec{w.spot == rightHand ? -1.0f : 1.0f, 0, 0} : Vec{0, w.spot == onBack ? 1.0f : -1.0f, 0};
    const int third = 3 - longest - thinnest;
    own[third] = own[(third + 1) % 3].cross(own[(third + 2) % 3]);
}

void fit(const Now& n, Worn& w) {
    const Thing t = thingOf(w.h);
    if (!t) return;
    const Vec low = t.low(), high = t.high(), wide = high - low, middle = (low + high) * 0.5f;
    Vec own[3];
    lay(w, wide, own);
    const auto half = [&](const Vec& along) { return (size(own[0].dot(along)) * wide.x + size(own[1].dot(along)) * wide.y + size(own[2].dot(along)) * wide.z) / 2; };
    const Axes& a = axesOf(n, w.spot);
    const Place& p = places_[w.spot];
    Vec at = p.at + a.off;
    if (w.spot == onHead) at.z += half({0, 0, 1}) - 0.03f;
    if (w.spot == onBack) at.y -= half({0, 1, 0});
    if (w.spot == onChest) at.y += half({0, 1, 0});
    if (w.stands && w.spot >= rightHand) at.z += half({0, 0, 1}); // held at its foot
    at += w.off;
    for (Vec& v : own) v = spun(spun(spun(v, {1, 0, 0}, w.turned.x), {0, 1, 0}, w.turned.y), {0, 0, 1}, w.turned.z);
    const Vec place = at - own[0] * middle.x - own[1] * middle.y - own[2] * middle.z;
    const auto toBone = [&](const Vec& v) { return a.right * v.x + a.forward * v.y + a.up * v.z; };
    native(Fact::Attach, w.h, n.player, a.bone, toBone(place), anglesOf(toBone(own[1]), toBone(own[2])), false, false, false, false, 2);
}

void drop(int i) {
    if (exists(worn[i].h)) native(Fact::Detach, worn[i].h, true, false), remove(worn[i].h);
    for (; i + 1 < count; i++) worn[i] = worn[i + 1];
    count--;
    if (chosen >= count) chosen = count - 1;
}

void came(Handle h, int ticket) {
    for (int i = 0; i < count; i++) {
        Worn& w = worn[i];
        if (w.ticket != ticket) continue;
        if (!h) return drop(i); // the maker has told why
        w.h = h;
        native(Fact::Collision, h, false, true, false);
        return fit(powers::now(), w);
    }
    remove(h);
}
bool ask(const Now& n, Worn& w) {
    w.h = {}, w.ticket = ++tickets;
    return maker::add({.kind = Kind::Object, .model = w.model, .place = n.place + Vec{0, 0, 4}, .heading = n.heading, .tag = w.ticket, .done = came});
}
bool put(uint64_t model, int spot, const Vec& turned_ = {}, bool stands = false) {
    if (count == mostWorn) return say(name, "ten are the most"), false;
    Worn& w = worn[count];
    w = {{}, model, spot, 0, {}, turned_, stands, 0};
    if (!ask(powers::now(), w)) return say(name, maker::lastProblem()), false;
    chosen = count++;
    return true;
}

void frame(const Now& n) {
    if (wearer != n.player) { // another body
        for (Axes& a : axes) a = {};
        const bool isFirst = !wearer;
        wearer = n.player, nextAt = 0;
        for (int i = 0; i < count && !isFirst; i++)
            if (exists(worn[i].h)) native(Fact::Detach, worn[i].h, true, false), fit(n, worn[i]);
    }
    if (n.ms < nextAt) return;
    nextAt = n.ms + 400;
    const bool hides = world::firstPerson != 0; // they would be right in front of the eyes
    for (int i = 0; i < count; i++) {
        Worn& w = worn[i];
        if (!w.h) continue; // on its way
        if (!exists(w.h)) {
            if (++w.lost > 5 || !ask(n, w)) drop(i--);
            continue;
        }
        if (!native<bool>(Fact::IsAttached, w.h)) fit(n, w);
        if ((hides || isHiding) && w.spot <= overHead) native(Fact::Visible, w.h, !hides);
    }
    isHiding = hides;
}

const char* nameOf(uint64_t model) {
    const int row = objects.find(model);
    return row < 0 ? "Something" : objects.name(row);
}
Worn* current() {
    if (count && chosen < 0) chosen = count - 1;
    return count ? &worn[chosen] : (say(name, "put something on first"), nullptr);
}

struct Ready {
    uint64_t model;
    int spot;
    Vec turned;
    bool stands;
    const char* name;
};
constexpr Ready ready[] = {
    {0x3505fbfe0f42198f, onHead, {}, false, "Traffic cone"},
    {0x93960d9cb1fc91fb, overHead, {}, false, "Pumpkin head"},
    {0xf21351619da41a15, overHead, {}, false, "Watermelon head"},
    {0x7b6178e02aee5083, overHead, {}, false, "TV head"},
    {0x1be83b68e17c94dc, overHead, {pi, 0, 0}, false, "Bucket over the head"},
    {0xcb48b43c46eebca5, overHead, {}, false, "Diving helmet"},
    {0xe49bdaf9b59afe7e, onHead, {}, false, "Rubber duck"},
    {0x32486c93e6f55d94, onHead, {}, false, "Toilet"},
    {0xc1114394a87fb245, onBack, {}, false, "Surfboard"},
    {0x05a8182419f36cc0, onBack, {}, false, "Electric guitar"},
    {0x1d55686244d7a32a, onBack, {}, false, "Axe"},
    {0xa771f05517cd6fe8, onBack, {}, false, "Stuffed alligator"},
    {0x992c7f4de2e27e16, waist, {}, false, "Flamingo float"},
    {0xbf89c56d27f796fa, rightHand, {}, true, "Balloons"},
    {0xfa161dcb900a9258, leftHand, {}, false, "Boombox"},
};
int find(const Ready& r) {
    for (int i = 0; i < count; i++)
        if (worn[i].model == r.model) return i;
    return -1;
}

}

const Power wearPower = {name, [] { return count > 0; }, frame, [] {
                             maker::cancel(came);
                             while (count) drop(count - 1);
                             wearer = {};
                             return true;
                         }};

void cast::wearReady(int which) {
    const Ready& r = ready[which];
    if (const int i = find(r); i >= 0) return drop(i), say(r.name, "off");
    if (put(r.model, r.spot, r.turned, r.stands)) say(r.name, "on");
}
void cast::tellReady(int which, Text& out) { out << (find(ready[which]) >= 0 ? "On" : "Off"); }
void cast::wearObject(int row) {
    if (put(objects.rows[row].key, wearSpot)) say(objects.name(row), "on");
}
void cast::wearLooked() {
    const Handle h = lookedAt(powers::now(), Kind::Object);
    if (!h) return say(name, "look at a thing. Walls and streets are none");
    const uint64_t model = thingOf(h).model();
    if (put(model, wearSpot)) say(nameOf(model), "on");
}
void cast::wearSpotChanged() {
    if (!count || chosen < 0) return;
    Worn& w = worn[chosen];
    w.spot = wearSpot, w.off = {}, w.stands = false;
    if (exists(w.h)) fit(powers::now(), w);
}
void cast::spinWorn(int, int by) {
    if (!current()) return;
    chosen = (chosen + (by < 0 ? count - 1 : 1)) % count;
    wearSpot = worn[chosen].spot;
}
void cast::tellWorn(int, Text& out) {
    if (!count) return void(out << "Nothing");
    out << nameOf(worn[chosen < 0 ? count - 1 : chosen].model);
    if (count > 1) out << " (" << (chosen < 0 ? count : chosen + 1) << "/" << count << ")";
}
void cast::moveWorn(int way, int by) {
    Worn* const w = current();
    if (!w) return;
    const auto to = static_cast<float>(by);
    constexpr float step = 0.02f, angle = 10 * pi / 180;
    switch (way) {
    case leftRight: w->off.x = clamp(w->off.x + to * step, -3, 3); break;
    case nearFar: w->off.y = clamp(w->off.y + to * step, -3, 3); break;
    case downUp: w->off.z = clamp(w->off.z + to * step, -3, 3); break;
    case turnBy: w->turned.z = turned(w->turned.z - to * angle); break;
    case tiltBy: w->turned.x = turned(w->turned.x + to * angle); break;
    default: w->turned.y = turned(w->turned.y + to * angle); break;
    }
    if (exists(w->h)) fit(powers::now(), *w);
}
void cast::tellWornMove(int way, Text& out) {
    if (!count) return void(out << "-");
    const Worn& w = worn[chosen < 0 ? count - 1 : chosen];
    const auto whole_ = [](float v) { return static_cast<int>(v + (v < 0 ? -0.5f : 0.5f)); };
    if (way < turnBy) out << whole_(part(w.off, way == leftRight ? 0 : way == nearFar ? 1 : 2) * 100) << " cm";
    else out << whole_((way == turnBy ? w.turned.z : way == tiltBy ? w.turned.x : w.turned.y) * 180 / pi) << " deg";
}
void cast::takeWornOff() {
    if (!current()) return;
    say(nameOf(worn[chosen].model), "off");
    drop(chosen);
}
void cast::takeAllOff() {
    maker::cancel(came);
    while (count) drop(count - 1);
    say(name, "all off");
}

constexpr Catalog cast::wearables = {"Wear what", tables::objectRows, size(tables::objectRows), tables::objectGroups, size(tables::objectGroups), tables::objectMakes, 0, Icon::Box, 3, "Put it on", cast::wearObject};

}
