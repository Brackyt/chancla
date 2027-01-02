// Guns on any vehicle. Bullets are the game's own. All others fly as ours do: a thing that one sees, a light, and a blow where
// it lands.
#include "aim.h"
#include "cars.h"
#include "cast.h"
#include "menu.h"
#include "parts.h"

namespace chancla {

int cars::guns, cars::gunButton, cars::gunAim;
constexpr const char* const cars::gunNames[] = {"Off", "Bullets", "Rockets", "Fireworks", "Fireballs", "Watermelons", "Paint"};
constexpr const char* const cars::gunButtons[] = {"Hold L3", "Hold R1", "Hold L1", "Hold Square"};
constexpr const char* const cars::gunAims[] = {"Straight ahead", "Where I look", "At whoever is in front"};

namespace {

using namespace cars;

constexpr uint32_t machineGun = 0xf2fb85f4; // Goodwin LMG 6
constexpr uint64_t melonModel = 0x87b6f2ea54816d80, bottleModel = 0xd0f951bba2301c1c; // prop_am_watermelon_exp_01a, prop_am_rocketfuel_bottle_01a
constexpr int shots = 8, melons = 4; // the first ones are bottles
constexpr float farthest = 220;

struct Kind_ {
    int blow, every; // ms
    float speed, falls;
    int red, green, blue;
};
constexpr Kind_ kinds[] = {{}, {0, 70, 0, 0, 255, 200, 90}, {40, 420, 110, 0, 255, 140, 40}, {21, 260, 80, 2, 255, 90, 220}, {2, 300, 60, 6, 255, 90, 20}, {0, 350, 55, 9.81f, 90, 255, 90}, {49, 180, 70, 4, 90, 160, 255}};
static_assert(size(kinds) == size(gunNames));

struct Shot {
    bool isFlying;
    int kind;
    Vec at, speed;
    uint64_t since;
};
constinit Shot shot[shots] = {};
Handle body[shots], car;
uint64_t nextAt;
int side_ = 1, asked, flying_;

bool isMelon(int i) { return i >= shots - melons; }
void came(Handle h, int i) {
    if (!h) return; // they are seen by their light too
    if (!guns || exists(body[i])) return remove(h);
    body[i] = h;
    native(Fact::Collision, h, false, true, false);
    hold(h, true);
    native(Fact::Visible, h, false);
}
void order(const Now& n) {
    if (asked) return;
    asked = 1;
    for (int i = 0; i < shots; i++)
        if (!exists(body[i])) maker::add({.kind = Kind::Object, .model = isMelon(i) ? melonModel : bottleModel, .place = n.place + Vec{0, 0, 5 + 0.5f * static_cast<float>(i)}, .heading = 0, .tag = i, .done = came});
}

// Who is in front of the vehicle, nearest to its middle.
bool targetOf(const Now& n, const Vec& from, Vec& to) {
    constexpr float reach = 130, widest = 0.35f;
    const Vec way = n.carThing.forward().unit();
    float best = 1;
    static constexpr Kind both[] = {Kind::Car, Kind::Person};
    for (const Kind kind : both) {
        const Things all(kind);
        for (int i = 0; i < all.slots(); i++) {
            const Thing t = all[i];
            if (!t || t == n.carThing || t == n.body || (kind == Kind::Person && !t.isOut())) continue;
            const Vec d = t.place() - from;
            const float along = d.dot(way);
            if (along < 3 || along > reach) continue;
            const float off = (d - way * along).size() / along / widest + along / reach * 0.3f;
            if (off >= best || (d - way * along).size() / along > widest) continue;
            const Handle h = handleOf(t);
            if (!h || cast::isOurs(h) || isEscort(h) || (kind == Kind::Person && (native<bool>(Fact::IsDead, h, true) || rideOf(h) == n.car))) continue;
            best = off, to = t.place();
        }
    }
    return best < 1;
}

void fire(const Now& n) {
    const Kind_& k = kinds[guns];
    nextAt = n.ms + static_cast<uint64_t>(k.every);
    side_ = -side_;
    const Thing& t = n.carThing;
    const Vec low = t.low(), high = t.high();
    Vec from = t.world({static_cast<float>(side_) * high.x * 0.6f, high.y + 0.4f, mix(low.z, high.z, 0.45f)});
    Vec to = from + t.forward().unit() * farthest;
    if (gunAim == 1) {
        to = lookedPlace(n, farthest, n.car);
        // To the side or behind they come from the roof.
        if ((to - t.place()).unit().dot(t.forward().unit()) < 0.5f) from = t.world({static_cast<float>(side_) * high.x * 0.5f, 0, high.z + 0.5f});
    } else if (gunAim == 2) {
        targetOf(n, from, to);
    }
    const Vec way = (to - from).unit();
    native(Fact::LightNow, from, k.red, k.green, k.blue, 4.0f, 12.0f);
    if (guns == 1) return native(Fact::Bullet, from, from + way * farthest, 45, true, machineGun, n.player, true, -1.0f, false);
    for (int i = guns == 5 ? shots - melons : 0; i < (guns == 5 ? shots : shots - melons); i++) {
        if (shot[i].isFlying) continue;
        // Falling ones are aimed a little higher.
        const float seconds = least((to - from).size(), 90.0f) / k.speed;
        shot[i] = {true, guns, from, way * k.speed + n.velocity + Vec{0, 0, k.falls * seconds / 2}, n.ms}, flying_++;
        return;
    }
}

void land(Shot& s, const Now& n, const Vec& where, Handle what) {
    const Kind_& k = kinds[s.kind];
    const bool isClose = (where - n.place).size() < 9; // our own vehicle should survive it
    native(Fact::Explode, where, k.blow, 0, isClose ? 0.3f : 1.0f, true, false, isClose ? 0.0f : 0.4f);
    if (!exists(what) || what == n.car || isPerson(what)) return;
    native(Fact::Wake, what);
    setVelocity(what, velocityOf(what) + s.speed.unit() * 8 + Vec{0, 0, 4});
}

void fly(const Now& n) {
    flying_ = 0;
    for (int i = 0; i < shots; i++) {
        Shot& s = shot[i];
        if (!s.isFlying) continue;
        const Kind_& k = kinds[s.kind];
        s.speed.z -= k.falls * n.gameSeconds;
        const Vec to = s.at + s.speed * n.gameSeconds;
        Vec hit = to;
        Handle what = {};
        float water;
        const bool isHit = (to - s.at).size() > 0.001f && lineHits(s.at, to + s.speed.unit() * 0.3f, 0x1f, n.ms - s.since < 250 || !exists(body[i]) ? n.car : body[i], hit, &what);
        const bool isWet = !isHit && waterAt(to, water) && to.z < water;
        s.at = isHit ? hit : to;
        if (isHit || isWet) s.isFlying = false, land(s, n, s.at, what);
        else if (!to.isSane()) s.isFlying = false;
        else if (n.ms - s.since > 2600) s.isFlying = false, land(s, n, s.at, {}); // it met nothing: a blow in the air
        flying_ += s.isFlying;
        if (s.isFlying) native(Fact::LightNow, s.at, k.red, k.green, k.blue, 7.0f, 14.0f);
        if (!exists(body[i])) continue;
        native(Fact::Visible, body[i], s.isFlying);
        setPlace(body[i], s.at);
        if (s.isFlying) turn(body[i], isMelon(i) ? Vec{static_cast<float>(n.ms % 628) / 100, 0, 0} : Vec{angleOfSine(clamp(s.speed.unit().z, -1, 1)) - pi / 2, 0, headingOf(s.speed)}, {});
    }
}

void clear() {
    maker::cancel(came);
    for (Handle& h : body)
        if (h) remove(h), h = {};
    for (Shot& s : shot) s = {};
    asked = flying_ = 0, car = {};
}

void frame(const Now& n) {
    if (flying_) fly(n);
    if (!guns || !n.isDriving || n.isDead || n.inScene) {
        if (!flying_ && asked && !guns) clear();
        return;
    }
    if (guns > 1) order(n);
    if (car != n.car) car = n.car, say("Vehicle guns", gunButtons[gunButton]);
    static constexpr uint32_t buttons[] = {button::l3, button::r1, button::l1, button::square};
    if (n.ms >= nextAt && !menu::isOpen() && (pad::held() & ~pad::kept() & buttons[gunButton])) fire(n);
}

}

const Power carGunsPower = {"Vehicle guns", [] { return guns || asked || flying_; }, frame, [] { return guns = 0, clear(), true; }};

}
