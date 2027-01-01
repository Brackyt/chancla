// The tornado. The game has none that anybody knows of, so the funnel is made of things that fly in circles.
#include "make.h"
#include "menu.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int toys::tornado, toys::tornadoGoes, toys::tornadoForce = 100, toys::tornadoMe, toys::tornadoSky = 1;
constexpr const char* const toys::tornadoWays[] = {"With you", "Its own way", "Stays there"};

namespace {

using namespace toys;

constexpr float reach = 38, top = 40;
constexpr int thunder = 13; // in the list of the weathers
constexpr uint64_t rubbish[] = {0x35f5462802a4e56e, 0xe402052cd5382ef2, 0xa96a198da252988f, 0x23e0a1bfb0cf40c9, 0x259a48a75b62b4fb, 0xe029b9c8285583de, 0x9fcd2050cdd6359e, 0x8608500c18d20b3b}; // sheets, planks, boxes, tyres
constexpr int mostRubbish = 32, mostCaught = 26;

struct Caught {
    Handle who;
    uint32_t id;
    bool isPerson, isUp;
    uint64_t since, thrownAt;
    Carried carried;
};
constinit Caught caught[mostCaught] = {};
constinit Made<mostRubbish> funnel = {};
int count, ordered;
Vec foot; // where it touches the ground
float turnedBy, wander, ownWay;
bool isThere, isSkyOurs;
uint64_t lookAt, groundAt, flashAt;

void came(Handle h, int) {
    if (!h) return;
    if (!isThere) return remove(h);
    hold(h, true);
    native(Fact::Collision, h, false, true, false);
    funnel.add(h);
}

void sky(bool isDark) {
    if (isDark == isSkyOurs || (isDark && world::weather)) return;
    isSkyOurs = isDark;
    if (!isDark && world::weather != thunder) return; // somebody chose another one meanwhile
    world::weather = isDark ? thunder : 0;
    world::weatherChanged();
}

void go(const Now& n) {
    const float speed = n.velocity.flat(), dt = n.gameSeconds;
    if (!isThere || (foot - n.place).flat() > 220) {
        foot = n.place + ahead(n.heading) * (45 + speed * 2), foot.z = n.place.z;
        ownWay = n.heading + 0.6f, groundAt = 0, isThere = true;
    }
    wander += dt * 0.35f;
    Vec to = foot;
    if (tornadoGoes == 0) to = n.place + ahead(wander) * 30 + n.velocity * 1.2f; // round and round us
    if (tornadoGoes == 1) ownWay += sine(wander * 2.3f) * 0.5f * dt, to = foot + ahead(ownWay) * 20;
    Vec way = to - foot;
    way.z = 0;
    const float most_ = tornadoGoes == 1 ? 9 : most(12.0f, speed * 1.15f), far = way.size();
    if (far > 0.5f) foot += way * (least(most_, far) * dt / far);
    if (n.ms < groundAt) return;
    groundAt = n.ms + 150;
    float ground;
    if (surfaceBelow(foot + Vec{0, 0, 25}, ground)) foot.z = mix(foot.z, ground, size(ground - foot.z) > 15 ? 1 : 0.5f);
}

float wideAt(float height) { return 2.5f + height * 0.3f; }

void show(const Now& n) {
    turnedBy = turned(turnedBy + 4.2f * n.gameSeconds);
    if (ordered < mostRubbish && maker::waiting() < 6) {
        const float height = static_cast<float>(ordered) / mostRubbish * top;
        if (maker::add({.kind = Kind::Object, .model = rubbish[ordered % size(rubbish)], .place = foot + Vec{0, 0, height}, .heading = 0, .tag = ordered, .done = came})) ordered++;
        else ordered = mostRubbish;
    }
    for (int i = 0; i < funnel.count; i++) {
        const Handle h = funnel.list[i];
        if (!exists(h)) continue;
        // Each rises slowly and begins again at the ground. Near the ground they turn faster.
        const auto k = static_cast<float>(i);
        const float rise = k / mostRubbish + static_cast<float>(n.ms % 9000) / 9000, height = (rise - whole(rise)) * top, wide = wideAt(height) * (0.85f + 0.3f * sine(k * 2.1f));
        const float angle = turnedBy * (i % 2 ? 1 : 2) + k * 2.4f; // whole turns, so that nothing jumps when it begins anew
        setPlace(h, foot + Vec{cosine(angle) * wide, sine(angle) * wide, height + 0.3f});
        native(Fact::SetRotation, h, Vec{sine(angle + k) * 1.2f, cosine(angle * 2 + k) * 1.5f, turned(angle * 2)}, 2, true);
    }
    if (tornadoSky && n.ms > flashAt) {
        if (flashAt) native(Fact::Flash);
        flashAt = n.ms + 4000 + static_cast<uint64_t>(chance() * 7000);
    }
}

void look(const Now& n) {
    if (n.ms < lookAt) return;
    lookAt = n.ms + 120;
    static Near near[5];
    static constexpr Kind kinds[] = {Kind::Car, Kind::Person};
    for (const Kind kind : kinds) {
        const bool isPerson = kind == Kind::Person;
        const int found = nearest(kind, foot, isPerson ? 15 : reach, near, size(near), [&](Thing t) {
            if (t == n.body || (t == n.carThing && !tornadoMe) || (isPerson && !t.isOut())) return false;
            for (int i = 0; i < count; i++)
                if (caught[i].id == t.id()) return false;
            return true;
        });
        for (int i = 0; i < found && count < mostCaught; i++) {
            const Handle h = handleOf(near[i].thing);
            if (!h || (isPerson && native<Handle>(Fact::CarOf, h, false))) continue;
            if (!isPerson) native(Fact::Wake, h);
            caught[count++] = {h, near[i].thing.id(), isPerson, false, n.ms, 0, {}};
        }
    }
}

void letGo(const Caught& c) {
    if (c.isPerson && !c.thrownAt) Carried::end(c.who);
}

// Round it, closer and up. At the top they are thrown out.
void pull(const Now& n) {
    const float force = static_cast<float>(tornadoForce) / 100, dt = n.gameSeconds;
    int flying = 0;
    for (int i = 0; i < count; i++) {
        Caught& c = caught[i];
        const Vec d = exists(c.who) ? placeOf(c.who) - foot : Vec{1000, 0, 0};
        const float far = most(d.flat(), 0.1f), height = d.z;
        if (far > reach * 1.6f || (c.thrownAt && n.ms - c.thrownAt > 3500) || (c.who == n.car && !tornadoMe)) {
            letGo(c), caught[i--] = caught[--count];
            continue;
        }
        if (c.thrownAt) continue;
        if (c.isPerson) c.carried.limp(c.who, n.ms);
        const Vec out = Vec{d.x, d.y, 0} * (1 / far), round = {-out.y, out.x, 0};
        c.isUp = height > 4;
        flying += c.isUp;
        if (height > top || n.ms - c.since > 16000) {
            letGo(c), c.thrownAt = n.ms;
            setVelocity(c.who, (round * (24 + 14 * chance()) + out * 14 + Vec{0, 0, 7}) * force);
            continue;
        }
        const float near = clamp(1 - far / reach, 0, 1), up = far < 15 ? 4 + 8 * near : 1.3f;
        const Vec want = (round * (7 + 17 * near) - out * clamp((far - wideAt(height) - 2) * 0.9f, -9, 11) + Vec{0, 0, up}) * force;
        if (c.isPerson && !c.isUp) c.since = n.ms;
        // What goes round flies outwards, and everything falls: both are taken back here.
        const Vec v = velocityOf(c.who);
        const float turning = v.dot(round), held = far < 25 ? least(turning * turning / most(far, 3.0f), 160.0f) : 0;
        setVelocity(c.who, mix(v, want, clamp(3.2f * dt, 0, 1)) - out * (held * dt) + Vec{0, 0, c.isUp || far < 15 ? gravity * dt : 0});
        if (c.isUp && chance() < dt * 2) native(Fact::SetSpin, c.who, Vec{chance() * 5 - 2.5f, chance() * 5 - 2.5f, 1.5f + chance() * 2});
    }
    showScore("Tornado", static_cast<float>(flying), " in the air");
}

bool end() {
    if (isThere) report("tornado: things that show it: ", "", funnel.count);
    for (int i = 0; i < count; i++) letGo(caught[i]);
    isThere = false, count = ordered = 0, flashAt = 0;
    maker::cancel(came);
    sky(false);
    return funnel.clear(6);
}

void frame(const Now& n) {
    if (!tornado || n.isDead || n.inScene) return void(end()); // comes back after a scene
    sky(tornadoSky != 0);
    go(n), show(n), look(n), pull(n);
}

}

const Power stormPower = {"Tornado", [] { return tornado || isThere || funnel.count; }, frame, [] { return tornado = 0, end(); }};

}
