// Whoever attacks the player gets it back at once: they burn, fly away, blow up. Whether somebody attacks is read from what the
// game says about them: they fight us and shoot or hit right now, or the game counts them as the one who hurt us.
#include "cars.h"
#include "cast.h"
#include "player.h"

namespace chancla {

int player::revenge, player::revengeWhen;
constexpr const char* const player::revengeNames[] = {"Off", "They burn", "They fly away", "They blow up", "They fall over", "They drop dead"};
constexpr const char* const player::revengeWhens[] = {"They shoot or hit me", "They hurt me", "They come for me"};

namespace {

using namespace player;

enum : int { off, burns, flies, blows, falls, dies };

// What happens a moment later: somebody who still stood did not fly, and in the air a blow hurts nobody else.
struct Later {
    Handle who;
    Vec speed;
    uint64_t at;
    bool isBlow;
};
constinit Later later[12] = {};
int laterCount, got;
constinit PassedOver done = {};
uint64_t nextAt, hurtAt;
bool isClear;

void soon(Handle who, const Vec& speed, uint64_t at, bool isBlow) {
    if (laterCount < size(later)) later[laterCount++] = {who, speed, at, isBlow};
}

void giveBack(const Now& n, Handle who, const Vec& where, float far) {
    const Handle ride = rideOf(who);
    const bool isCar = ride && ride != n.car;
    const Handle what = isCar ? ride : who;
    Vec away = where - n.place;
    away.z = 0;
    const Vec up = away.unit() * (isCar ? 14 : 20) + Vec{0, 0, isCar ? 15.0f : 12.0f};
    switch (revenge) {
    case burns: native(Fact::Burn, what, 1.0f, 0, 0); break;
    case blows:
        if (isCar && far > 9) { native(Fact::CarExplode, ride, true, false, Handle{}); break; }
        soon(what, {}, n.ms + 550, true);
        [[fallthrough]];
    case flies:
        if (!isCar) knockOver(who);
        native(Fact::Wake, what), setVelocity(what, up), soon(what, up, n.ms + 70, false);
        break;
    case falls: isCar ? native(Fact::CarTyresBurst, ride, true), native(Fact::SetSpin, ride, Vec{0, 0, 4}) : knockOver(who); break;
    case dies: native(Fact::ForceDeath, who, n.player, 0u); break;
    default: break;
    }
    got++;
    if (got == 1) report("revenge: the first one got it back, number ", "", revenge);
}

void goOn(const Now& n) {
    for (int i = 0; i < laterCount; i++) {
        const Later l = later[i];
        if (n.ms < l.at) continue;
        later[i--] = later[--laterCount];
        if (!exists(l.who)) continue;
        if (!l.isBlow) { setVelocity(l.who, l.speed); continue; }
        const Vec where = placeOf(l.who);
        native(Fact::Explode, where, 0, 0, (where - n.place).size() < 7 ? 0.3f : 1.0f, true, false, 0.3f);
        if (isPerson(l.who)) native(Fact::ForceDeath, l.who, n.player, 0u);
    }
}

void look(const Now& n) {
    constexpr float reach = 110;
    constexpr int atOnce = 4;
    const bool asksWhoHurt = n.ms >= hurtAt && known(Fact::DamagedBy);
    if (asksWhoHurt) hurtAt = n.ms + 200;
    if (!isClear) isClear = true, native(Fact::DamageForget, n.player); // not for what was before
    static Near near[24];
    const int found = nearest(Kind::Person, n.place, reach, near, size(near), [&](Thing t) { return t != n.body && t.isOut() && !done.has(t.id(), n.ms); });
    int now = 0;
    bool wasHurt = false;
    for (int i = 0; i < found && now < atOnce; i++) {
        const Thing t = near[i].thing;
        const Handle h = handleOf(t);
        if (!h || cast::isOurs(h) || cars::isEscort(h)) continue;
        const bool isFoe = native<bool>(Fact::InCombat, h, n.player);
        const bool hurts = asksWhoHurt && (isFoe || !n.inMission || t.isStreet()) && native<bool>(Fact::DamagedBy, n.player, h, true, false);
        const bool attacks = isFoe && (revengeWhen == 2 || (revengeWhen == 0 && (native<bool>(Fact::IsShooting, h) || (near[i].distance < 3 && known(Fact::InMelee) && native<bool>(Fact::InMelee, h)))));
        if (!hurts && !attacks) continue;
        wasHurt = wasHurt || hurts;
        done.add(t.id(), n.ms);
        if (native<bool>(Fact::IsDead, h, true)) continue;
        giveBack(n, h, near[i].place, near[i].distance), now++;
    }
    if (wasHurt) native(Fact::DamageForget, n.player);
}

void frame(const Now& n) {
    goOn(n);
    if (!revenge) return void((isClear = false, got = 0));
    if (n.isDead || n.inScene || n.ms < nextAt) return;
    nextAt = n.ms + 30; // a shot is over quickly
    look(n);
}

}

const Power revengePower = {"Revenge", [] { return revenge || laterCount || isClear; }, frame, [] { return revenge = laterCount = got = 0, isClear = false, true; }};

}
