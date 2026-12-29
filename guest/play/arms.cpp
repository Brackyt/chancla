#include "catalog.h"
#include "make.h"
#include "player.h"

namespace chancla {

int player::endlessAmmo, player::noReload, player::rounds, player::noRecoil, player::force;
constexpr const char* const player::roundNames[] = {"Normal", "Explosive", "Fire", "Fireworks", "Lightning", "Water", "Foam", "Paint"};

namespace {

using namespace player;

// Gives one weapon after another. The game takes some frames for each.
class Gift {
public:
    void add(uint32_t id, bool hold) {
        if (count_ < size(waiting_)) waiting_[count_++] = {id, hold};
    }
    bool isBusy() const { return count_ > 0 || current_.id; }
    void cancel() { count_ = 0, current_ = {}; }
    int left() const { return count_; }

    void frame(const Now& n) {
        const uint64_t age = n.ms - since_;
        if (!current_.id) {
            if (count_ == 0) return;
            current_ = waiting_[0];
            for (int i = 1; i < count_; i++) waiting_[i - 1] = waiting_[i];
            count_--, since_ = n.ms, asked_ = false;
        } else if (native<bool>(Fact::WeaponHas, n.player, current_.id, 0, 0)) {
            if (asked_ && age < 250) return;
            if (current_.hold) equip(n.player, current_.id);
            current_ = {};
        } else if (!asked_) {
            asked_ = true;
            giveTo(n.body, current_.id);
        } else if (age > 4000) {
            const int row = weapons.find(current_.id);
            problem("G1", row < 0 ? "Weapon" : weapons.name(row), "the game did not give it");
            current_ = {};
        }
    }

private:
    struct One { uint32_t id; bool hold; };
    One waiting_[120] = {}, current_ = {};
    int count_ = 0;
    uint64_t since_ = 0;
    bool asked_ = false;
};
constinit Gift gift = {};

Handle holder;
uint64_t again, shotAt;
bool wasEndless, wasFull;
uint8_t recoil;
bool hasRecoil;

bool isOn() { return gift.isBusy() || endlessAmmo || noReload || rounds || noRecoil || force || hasRecoil || wasEndless || wasFull; }

// Where the player aims, and what is there.
bool aimedAt(const Now& n, float far, Vec& where, Handle& what) {
    const Vec eye = native<Vec>(Fact::CameraPlace), look = {at<float>(live(Fact::CameraAhead)), at<float>(live(Fact::CameraAhead) + 4), at<float>(live(Fact::CameraAhead) + 8)};
    const float length = look.size();
    if (length < 0.9f || length > 1.1f) return false;
    const Vec from = eye + look * 0.5f, to = eye + look * far;
    if (!lineHits(from, to, 0x1f, n.player, where, &what)) where = to, what = {};
    return true;
}

void onShot(const Now& n) {
    Vec where;
    Handle what;
    if (!aimedAt(n, 250, where, what)) return;
    static constexpr int kinds[] = {-1, 0, 2, 21, 33, 10, 46, 49};
    const float far = (where - n.place).size();
    if (rounds && far > 7 && far < 245) native(Fact::Explode, where, kinds[rounds], 0, 1.0f, true, false, 0.6f);
    if (rounds == 4) native(Fact::Flash);
    if (force && what && what != n.car) {
        const Vec push = (where - n.place).unit() * static_cast<float>(force);
        native(Fact::Wake, what);
        setVelocity(what, velocityOf(what) + push + Vec{0, 0, static_cast<float>(force) * 0.35f});
    }
}

void frame(const Now& n) {
    if (n.isDead) return gift.cancel();
    gift.frame(n);
    const bool isNew = holder != n.player;
    holder = n.player;
    if (n.ms > again || isNew) {
        again = n.ms + 300;
        if (endlessAmmo || wasEndless) native(Fact::AmmoEndless, n.player, endlessAmmo != 0), wasEndless = endlessAmmo;
        if (noReload || wasFull) native(Fact::ClipEndless, n.player, noReload != 0), wasFull = noReload;
        if (noRecoil && !hasRecoil && known(Fact::Recoil)) recoil = game<uint8_t>(Fact::Recoil), hasRecoil = true;
        if (hasRecoil) gameSet<uint8_t>(Fact::Recoil, noRecoil ? 0 : recoil), hasRecoil = noRecoil;
    }
    if ((rounds || force) && n.ms - shotAt > 90 && native<bool>(Fact::IsShooting, n.player)) shotAt = n.ms, onShot(n);
}

bool stop() {
    gift.cancel();
    endlessAmmo = noReload = rounds = noRecoil = force = 0;
    if (exists(holder) && wasEndless) native(Fact::AmmoEndless, holder, false);
    if (exists(holder) && wasFull) native(Fact::ClipEndless, holder, false);
    if (hasRecoil) gameSet<uint8_t>(Fact::Recoil, recoil);
    wasEndless = wasFull = hasRecoil = false;
    return true;
}

}

const Power armsPower = {"Weapons", isOn, frame, stop};

void player::giveTo(Thing body, uint32_t id) {
    const uint64_t inventory = body ? routine<uint64_t(uint32_t)>(Fact::Inventory)(body.id()) : 0;
    const uint64_t holder = isPointer(inventory) ? at<uint64_t>(inventory + 0x18) : 0;
    if (!isPointer(holder)) return;
    alignas(16) static uint8_t item[0x90], options[0x70];
    __builtin_memset(item, 0, sizeof item), __builtin_memset(options, 0, sizeof options);
    const auto put = [](uint32_t place, uint32_t v) { __builtin_memcpy(item + place, &v, 4); };
    const int row = weapons.find(id);
    const bool isThrown = row >= 0 && weapons.rows[row].group == 6;
    put(0x64, id), put(0x70, 0xbc9403c8), put(0x74, isThrown ? 5 : 0), put(0x78, 0xa1212100);
    uint32_t request = 0;
    const Locked lock;
    routine<void(uint32_t*, uint64_t, const void*, const void*)>(Fact::WeaponGive)(&request, holder + 0x190, item, options);
}
void player::equip(Handle who, uint32_t id) { native(Fact::WeaponEquipA, who, 1), native(Fact::WeaponEquipB, who, id, 1, 0, 0, 1, 0); }

void player::useWeapon(int row) {
    gift.add(static_cast<uint32_t>(weapons.rows[row].key), true);
    say(weapons.name(row), "yours");
}

void player::allWeapons() {
    if (gift.isBusy()) return say("All weapons", "still coming");
    for (int i = 0; i < weapons.count; i++)
        if (weapons.rows[i].group < 7) gift.add(static_cast<uint32_t>(weapons.rows[i].key), false);
    say("All weapons", "coming one by one");
}

constexpr Catalog weapons = {"All weapons", tables::weaponRows, size(tables::weaponRows), tables::weaponGroups, size(tables::weaponGroups), tables::weaponMakes, 0,
                             Icon::Gun, 1, "Take it", player::useWeapon};

}
