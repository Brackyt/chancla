// Cash. The game keeps it as things in the player's inventory.
#include "menu.h"
#include "player.h"

namespace chancla {

namespace {

constexpr uint32_t money = 0x7c407083, cashAccount = 0x96f2de61, cashItem = 0x64c35a35, cashSource = 0xe9458527, asReward = 0xbc9403c8;
constexpr int64_t walletHolds = 20000;

// From the player to the inventory itself. The first routine gives only what holds it; handing that one on closes the
// game. `ready` tells that the inventory is loaded.
uint64_t inventoryOf(Thing body) {
    const Calling calling(Fact::Inventory);
    const uint64_t holder = routine<uint64_t(uint32_t)>(Fact::Inventory)(body.id());
    const uint64_t inventory = follow(holder, 0x18), store = follow(inventory, 0x10);
    return isPointer(inventory) && isPointer(store) && at<uint64_t>(store + 0x70) ? inventory : 0;
}

int64_t cashIn(uint64_t inventory) {
    const Calling calling(Fact::MoneyCount);
    return routine<int64_t(uint64_t, uint32_t, uint32_t)>(Fact::MoneyCount)(inventory, money, cashAccount);
}

uint64_t lookAt;
int64_t before;
bool isTold; // how much there is now

void frame(const Now& n) {
    if (!lookAt || n.ms < lookAt) return;
    lookAt = 0;
    const uint64_t inventory = inventoryOf(n.body);
    if (!inventory) return;
    const int64_t now = cashIn(inventory);
    if (now <= before) return problem("M4", "Money", "nothing arrived");
    if (isTold) say("Money", now, " dollars in the wallet now");
}

// Puts it into the wallet, as far as there is room. What really arrived is looked at a moment later.
bool give(int64_t dollars, bool tells) {
    const Now& n = powers::now();
    if (n.isDead || n.inScene) return say("Money", "not right now"), false;
    const uint64_t inventory = inventoryOf(n.body);
    if (!inventory) return problem("M1", "Money", "the inventory is not there"), false;
    // Reading comes first. When the number makes no sense, this is not the wallet, and nothing is written.
    const int64_t now = cashIn(inventory);
    if (now < 0 || now > 100000000) return problem("M2", "Money", "the wallet cannot be read"), false;
    if (now >= walletHolds) return say("Money", "the wallet is full"), false;
    static struct { uint32_t item; float number; uint32_t zero; } what;
    alignas(16) static struct { uint64_t kind, a, reason, source; uint32_t count, room; const void* what; uint64_t d[2]; } deposit;
    alignas(16) static uint32_t request[4];
    static_assert(sizeof deposit == 0x40);
    what = {cashItem, static_cast<float>(least<int64_t>(dollars, walletHolds - now)) / static_cast<float>(most<uint64_t>(1, live(Fact::CashWorth))), 0};
    deposit = {live(Fact::MoneyClass), 0, asReward, cashSource, 1, 1, &what, {}};
    request[0] = 0;
    {
        const Calling calling(Fact::MoneyGive);
        routine<void(uint32_t*, uint64_t, const void*)>(Fact::MoneyGive)(request, inventory, &deposit);
    }
    if (!request[0] || request[0] == game<uint32_t>(Fact::GiveFailed)) return problem("M3", "Money", "the game refused"), false;
    before = now, lookAt = n.ms + 1500, isTold = tells;
    return true;
}

}

const Power moneyPower = {"Money", [] { return lookAt != 0; }, frame, [] { return lookAt = 0, true; }};

void player::cash() { give(10000, true); }
bool player::pay(int dollars) { return have<Fact::MoneyGive, Fact::Inventory, Fact::MoneyClass, Fact::MoneyCount>() && give(dollars, false); }

}
