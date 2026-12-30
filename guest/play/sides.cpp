// Who hates whom. The game's people belong to sides, and who is told to attack somebody of a side they have nothing against
// may only point a gun at them. Our own sides make it clear.
#include "cast.h"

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

}
