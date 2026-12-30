// Who hates whom. The game's people belong to sides, and who is told to attack somebody of a side they have nothing against
// may only point a gun at them. Our own sides make it clear.
#include "aim.h"
#include "cast.h"
#include "player.h"

namespace chancla {

uint32_t cast::sideOf(Camp camp) {
    static constexpr uint32_t names[] = {joaat("chancla_prey"), joaat("chancla_dead"), joaat("chancla_riot_a"), joaat("chancla_riot_b"), joaat("chancla_riot_c"), joaat("chancla_foe")};
    alignas(16) static uint32_t out[4];
    out[0] = 0;
    native<bool>(Fact::SideAdd, names[camp], &out[0]);
    return out[0] ? out[0] : names[camp];
}

void cast::hate(uint32_t who, uint32_t whom) {
    constexpr int hates = 5;
    if (who && whom && who != whom) native(Fact::SideFeel, hates, who, whom);
}

// Fights to the end, on foot, and also without a weapon against somebody who has one.
void cast::makeFearless(Handle h) {
    constexpr int usesVehicles = 1, shootsFromVehicles = 2, leavesVehicles = 3, alwaysFights = 5, alwaysFlees = 17, alsoUnarmed = 46;
    native(Fact::CombatAttribute, h, usesVehicles, false), native(Fact::CombatAttribute, h, shootsFromVehicles, false), native(Fact::CombatAttribute, h, leavesVehicles, true);
    native(Fact::CombatAttribute, h, alwaysFights, true), native(Fact::CombatAttribute, h, alwaysFlees, false), native(Fact::CombatAttribute, h, alsoUnarmed, true);
    constexpr int all = 0x7ff, neverFlees = 0x200, neverCowers = 0x400;
    native(Fact::FleeRules, h, all, false), native(Fact::FleeRules, h, neverFlees | neverCowers, true);
}

void cast::engage(const Now& n, Duel& d, Handle who, Handle target) {
    d = {n.ms, n.ms, 0, 0, 0, false, false};
    native(Fact::Attack, who, target, 0, 0, 0, 0);
}
void cast::watch(const Now& n, Duel& d, Handle who) {
    if (native<bool>(Fact::IsShooting, who)) d.shotAt = n.ms;
}
void cast::fightOn(const Now& n, Duel& d, Handle who, Handle target, uint32_t gun, int harm, float pace) {
    constexpr uint32_t bareHands = 0xa2719263;
    const Vec at = placeOf(who), to = placeOf(target);
    const float far = (to - at).size(), reach = gun ? 40 : 2.2f;
    const bool isFighting = native<bool>(Fact::InCombat, who, target);
    if (gun && isFighting && n.ms - most(d.since, d.shotAt) < 3000) return; // the game does it
    if (!gun) {
        // With the fists the game's order comes first, also for the last steps: told to walk up again and again, nobody gets to hit.
        constexpr int gameTries = 2;
        constexpr float close = 9;
        if (native<bool>(Fact::InMelee, who)) d.shotAt = n.ms;
        if (d.shotAt && n.ms - d.shotAt < 5000 && far < close) return;
        if (d.walks && far < close * 0.7f && d.tries < gameTries) {
            d.tries++, d.walks = false, d.since = d.toldAt = n.ms;
            return native(Fact::Attack, who, target, 0, 0, 0, 0);
        }
        if (!d.walks && far < close && n.ms - d.since < 5000) return;
    }
    Vec hit;
    const Vec way = (to - at).unit(), from = at + Vec{0, 0, 0.5f} + way * 0.9f;
    const bool isClear = far < reach && (!gun || far < 2.2f || !lineHits(from, to + Vec{0, 0, 0.3f}, 1, who, hit));
    if (!isClear) {
        if (gun && isFighting && !d.walks && n.ms - most(d.since, d.shotAt) < 6000) return; // it may find a way itself
        if (d.walks && n.ms - d.toldAt < 1500) return;
        d.walks = true, d.toldAt = n.ms;
        return native(Fact::GoToThing, who, target, -1, gun ? 6.0f : 0.8f, pace); // first how near, then how fast: 1 walks, 2 runs, 3 sprints
    }
    // Near enough: the game's order again, for how they stand and swing, and the harm from us.
    if (d.walks || (!isFighting && n.ms - d.toldAt > 1500)) d.walks = false, d.toldAt = n.ms, native(Fact::Attack, who, target, 0, 0, 0, 0);
    if (n.ms < d.actAt) return;
    d.isHelped = true, d.actAt = n.ms + (gun ? 450 : 900) + static_cast<uint64_t>(chance() * 400);
    const bool isMe = target == n.player;
    if (size(turned(headingOf(way) - headingOf(thingOf(who).forward()))) > 0.5f) native(Fact::SetHeading, who, headingOf(way)); // not in the middle of a swing
    if (gun) native(Fact::Bullet, from, to + Vec{chance() - 0.5f, chance() - 0.5f, 0.2f}, isMe ? least(harm, 8) : harm, true, gun, who, false, -1.0f, false);
    else if (!isMe || !player::godMode) native(Fact::Hurt, target, isMe ? least(harm, 7) : harm, 0, who, false, bareHands);
}

}
