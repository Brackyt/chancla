// The gun in your hands, piece by piece: what is attached to it, its colours and its camo. The game keeps a gun as a thing in
// the inventory with one other thing inside, and that one has a slot for each part. A part is changed the way the game's own
// scripts do it: a list of what goes and what comes, handed in as one. The gun is saved like that.
#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

int player::gunCamera = 1;

namespace {

constexpr uint32_t attachment = 0xc38fd3ef, look = 0x2740fceb; // the two groups of things that go onto a gun
constexpr uint32_t canBeOff = 0x1e05e71f, customised = 0x644afcbe, nameOfThing = 0x73186832, coating = 0x00dca6e6;

// What a slot is for. Those for looks are the same on every gun, the others are told apart by what goes in.
struct Known { uint32_t key; const char* name; };
constexpr Known lookSlots[] = {
    {0x06ff21b4, "Camo"}, {0xe52c5697, "Camo pattern"}, {0x8cf182e6, "Wood"}, {0xee5c0db9, "Reticle"},
    {0x02474cd2, "Metal colour"}, {0x45302dec, "Second metal colour"}, {0xaa5f82d3, "Third metal colour"}, {0x197d1eb0, "Inner metal colour"},
    {0x8d89d952, "Plastic colour"}, {0x9d70dbeb, "Second plastic colour"},
    {0x6c9aa1b6, "Metal finish"}, {0xcb1baf9f, "Second metal finish"}, {0x3dad1679, "Third metal finish"}, {0x79f7931e, "Inner metal finish"},
    {0xcf468d2a, "Plastic finish"}, {0xc312a58a, "Second plastic finish"}};
constexpr Known tags[] = { // the first one that a part has counts
    {0xd8fb41ab, "Sight"}, {0x526db5aa, "Iron sights"}, {0x862fea23, "Muzzle"}, {0xa2f2410c, "Barrel"}, {0x79ff1c54, "Magazine"}, {0x32615483, "Magazine well"},
    {0x4461aa29, "Stock"}, {0x85b25a13, "Pistol grip"}, {0x7b71efea, "Front grip"}, {0x29c82683, "Light"}, {0x66d7c874, "Light"}, {0xbf529e34, "Trigger"},
    {0xe748fb68, "Handguard"}, {0xb1ca3770, "Handguard"}, {0xad1c2c84, "Handguard"}, {0x46c7ca83, "Handguard"}, {0x6e818a20, "Handguard"}, {0x6eb313dd, "Handguard"}};

// ---- the game's list of all things
// Letters begin anywhere, and lists of 32-bit numbers at every fourth byte.
bool isPlace(uint64_t p, uint32_t each) { return p % each == 0 && isPointer(p & ~7ull); }
uint64_t list(uint64_t from, uint32_t place, uint32_t countPlace, uint32_t& count, uint32_t most = 65535) {
    const uint64_t first = isPointer(from) ? at<uint64_t>(from + place) : 0;
    count = isPlace(first, 4) ? at<uint16_t>(from + countPlace) : 0;
    if (count > most) count = 0;
    return first;
}
// Both lists are in order of the numbers.
uint64_t findIn(uint64_t first, uint32_t count, uint32_t each, uint32_t id) {
    uint32_t low = 0, high = count;
    while (low < high) {
        const uint32_t middle = (low + high) / 2;
        const uint64_t here = first + static_cast<uint64_t>(middle) * each;
        const uint32_t its = at<uint32_t>(here);
        if (its == id) return here;
        its < id ? low = middle + 1 : high = middle;
    }
    return 0;
}
constexpr uint32_t thingSize = 0x68;
struct Things { uint64_t first; uint32_t count; };
Things things() {
    Things t = {};
    t.first = list(game<uint64_t>(Fact::ItemCatalog), 0x58, 0x60, t.count);
    return t;
}
uint64_t typeOf(uint32_t id) {
    const Things all = things();
    const uint64_t thing = findIn(all.first, all.count, thingSize, id);
    return thing ? at<uint64_t>(thing + 8) : 0;
}

// ---- the game's texts, so that a part has its name in the language of the game
const char* textIn(uint64_t table, uint32_t groups, uint32_t key) {
    constexpr uint32_t each = 0x110, slots = 16;
    constexpr uint8_t unused = 0x80;
    for (uint32_t i = 0; i < groups; i++) {
        const uint64_t group = table + static_cast<uint64_t>(((key >> 7) + i) & (groups - 1)) * each;
        bool isFull = true;
        for (uint32_t s = 0; s < slots; s++) {
            const uint8_t tag = at<uint8_t>(group + s);
            isFull = isFull && tag != unused;
            if (tag != (key & 0x7f) || at<uint64_t>(group + 0x10 + 0x10 * s) != key) continue;
            const uint64_t text = at<uint64_t>(group + 0x18 + 0x10 * s);
            if (!isPointer(text)) return nullptr;
            const uint64_t kind = at<uint64_t>(text);
            uint64_t letters = 0;
            if (kind == live(Fact::TextPlain)) letters = at<uint64_t>(text + 8);
            else if (kind == live(Fact::TextForms) && at<uint64_t>(text + 8)) letters = isPointer(at<uint64_t>(text + 0x10)) ? at<uint64_t>(at<uint64_t>(text + 0x10)) : 0;
            return isPlace(letters, 1) ? reinterpret_cast<const char*>(letters) : nullptr;
        }
        if (!isFull) return nullptr;
    }
    return nullptr;
}
const char* gameText(uint32_t key) {
    if (!key || !have<Fact::TextFiles, Fact::TextPlain, Fact::TextForms>()) return nullptr;
    const uint64_t files = live(Fact::TextFiles), first = at<uint64_t>(files);
    const uint32_t count = at<uint32_t>(files + 0x10);
    for (uint32_t i = 0; isPointer(first) && count <= 0x10000 && i < count; i++) {
        const uint64_t file = at<uint64_t>(first + 0x10ull * i), head = isPointer(file) ? follow(at<uint64_t>(file + 0x10), 8) : 0;
        const uint32_t blocks = isPointer(head) ? at<uint32_t>(head + 8) : 0;
        if (!blocks || blocks > 8) continue;
        const uint64_t table = head + 0x10 + 8ull * blocks, groups = at<uint32_t>(table), rows = at<uint64_t>(table + 8);
        if (!groups || groups > 0x10000 || groups & (groups - 1) || !isPointer(rows)) continue;
        if (const char* const text = textIn(rows, static_cast<uint32_t>(groups), key)) return text;
    }
    return nullptr;
}
const char* textOf(uint32_t id, uint32_t what) {
    uint32_t count, fields;
    const uint64_t first = list(game<uint64_t>(Fact::ItemCatalog), 0x110, 0x118, count), about = findIn(first, count, 0x30, id);
    const uint64_t field = about ? list(about, 0x10, 0x18, fields, 64) : 0;
    for (uint32_t i = 0; field && i < fields; i++)
        if (at<uint32_t>(field + 0x18 * i) == what && at<uint16_t>(field + 0x18 * i + 0x10))
            if (const uint64_t value = at<uint64_t>(field + 0x18 * i + 8); isPlace(value, 4)) return gameText(at<uint32_t>(value));
    return nullptr;
}

// ---- what somebody has. A thing that is owned is an address here; 0 is none
uint32_t idOf(uint64_t owned) {
    const uint64_t about = at<uint64_t>(owned + 0x38);
    return isPointer(about) ? at<uint32_t>(about + 8) : 0;
}
uint32_t slotOf(uint64_t owned) { return at<uint32_t>(owned + 0x40); }
bool isUsed(uint64_t owned) { return at<uint32_t>(owned + 0x44) & 1; }
template <class Look> void eachInside(uint64_t owned, Look look) {
    uint32_t count;
    const uint64_t first = list(owned, 8, 0x10, count, 64);
    for (uint32_t i = 0; i < count; i++)
        if (const uint64_t inside = at<uint64_t>(first + 8ull * i); isPointer(inside)) look(inside);
}
uint64_t inventoryOf(Thing body) {
    const uint64_t holder = body ? routine<uint64_t(uint32_t)>(Fact::Inventory)(body.id()) : 0, all = isPointer(holder) ? at<uint64_t>(holder + 0x18) : 0;
    return isPointer(all) ? all : 0;
}
// The thing inside a gun that has the slots. Somebody may own the same gun twice: the one in the hands comes first, then one
// that is carried, then one that is put away.
uint64_t frameOf(uint64_t inventory, uint32_t gun) {
    const uint64_t first = at<uint64_t>(inventory + 0x3b8);
    const uint32_t count = at<uint32_t>(inventory + 0x3b4);
    uint64_t best = 0;
    int bestPlace = 0;
    const auto rank = [](int place) { return place == 0 ? 0 : place > 0 ? 1 : 2; };
    for (uint32_t i = 0; isPointer(first) && count <= 4096 && i < count; i++) {
        const uint64_t owned = at<uint64_t>(first + 8ull * i);
        if (!isPointer(owned) || idOf(owned) != gun) continue;
        const int place = at<int32_t>(owned + 0x50);
        if (best && rank(place) >= rank(bestPlace)) continue;
        eachInside(owned, [&](uint64_t inside) {
            uint32_t slots;
            list(typeOf(idOf(inside)), 0x18, 0x20, slots, 64);
            if (slots) best = inside, bestPlace = place;
        });
    }
    return best;
}
uint64_t inSlot(uint64_t frame, uint32_t slot) {
    uint64_t found = 0;
    eachInside(frame, [&](uint64_t part) { if (slotOf(part) == slot) found = part; });
    return found;
}

// ---- changing it. Numbers with 64 bits have their halves the other way round for scripts.
struct Number { uint32_t half[4]; };
Number numberOf(uint64_t owned) {
    return {{at<uint32_t>(owned + 0x24), at<uint32_t>(owned + 0x20), at<uint32_t>(owned + 0x2c), at<uint32_t>(owned + 0x28)}};
}
struct Kind { uint64_t unused[2], id; };
constinit Kind comes = {{}, 0xd21b3990df027728}, goes = {{}, 0x5c1d1191fbc36cf7};
struct Coming { const Kind* kind; uint32_t reason, unused[6], thing, count; Number into; uint32_t slot, more[2]; uint64_t last; };
struct Going { const Kind* kind; uint32_t reason, unused[2], thing; Number which; int64_t count; };
static_assert(__builtin_offsetof(Coming, thing) == 0x24 && __builtin_offsetof(Coming, into) == 0x2c && __builtin_offsetof(Coming, slot) == 0x3c && sizeof(Coming) == 0x50);
static_assert(__builtin_offsetof(Going, thing) == 0x14 && __builtin_offsetof(Going, which) == 0x18 && sizeof(Going) == 0x30);

constexpr int mostSlots = 48;
struct Wish { uint32_t slot, part; }; // part 0: nothing in there

// One list of changes at a time: handed in, then waited for, then the new parts are switched on.
class Change {
public:
    bool isBusy() const { return count_ > 0; }
    void ask(const Now& n, uint32_t gun, const Wish* wishes, int count) {
        const uint64_t inventory = inventoryOf(n.body), frame = inventory ? frameOf(inventory, gun) : 0;
        if (!frame) return problem("G3", "Gun workshop", "the gun cannot be read");
        const int list = native<int>(Fact::GunBegin, at<uint32_t>(inventory + 8), customised, -1);
        if (list < 0) return problem("G4", "Gun workshop", "the game is busy with something else");
        count_ = 0, gun_ = gun, since_ = n.ms, usedAt_ = 0;
        alignas(16) static Coming coming;
        alignas(16) static Going going;
        for (int i = 0; i < count && count_ < size(wish_); i++) {
            const uint64_t old = inSlot(frame, wishes[i].slot);
            const uint32_t is = old ? idOf(old) : 0;
            if (is == wishes[i].part) continue;
            if (old) going = {&goes, customised, {}, is, numberOf(old), 1}, native(Fact::GunAdd, list, &going);
            if (wishes[i].part) coming = {&comes, customised, {}, wishes[i].part, 1, numberOf(frame), wishes[i].slot, {}, 0}, native(Fact::GunAdd, list, &coming);
            wish_[count_++] = wishes[i];
        }
        const uint32_t request = native<uint32_t>(Fact::GunCommit, list); // always, or the list stays taken
        if (count_ && (!request || request == game<uint32_t>(Fact::GiveFailed))) count_ = 0, problem("G4", "Gun workshop", "the game refused that part");
    }
    void frame(const Now& n) {
        if (!count_) return;
        const uint64_t inventory = inventoryOf(n.body), frame = inventory ? frameOf(inventory, gun_) : 0;
        bool isDone = frame != 0;
        for (int i = 0; frame && i < count_; i++) {
            const uint64_t part = inSlot(frame, wish_[i].slot);
            if ((part ? idOf(part) : 0) != wish_[i].part) isDone = false;
            else if (part && !isUsed(part)) {
                isDone = false;
                if (n.ms < usedAt_) continue;
                alignas(16) static Number number;
                number = numberOf(part), native(Fact::GunUse, at<uint32_t>(inventory + 8), &number, true, customised);
            }
        }
        if (n.ms >= usedAt_) usedAt_ = n.ms + 200;
        if (isDone) return void(count_ = 0);
        if (n.ms - since_ < 3000) return;
        count_ = 0, problem("G5", "Gun workshop", "the part did not come");
    }
    void forget() { count_ = 0; }

private:
    Wish wish_[mostSlots] = {};
    int count_ = 0;
    uint32_t gun_ = 0;
    uint64_t since_ = 0, usedAt_ = 0;
};
constinit Change change = {};

// ---- what fits the gun in the hands
class Bench {
public:
    uint32_t gun() const { return gun_; }
    int kinds() const { return slots_; }
    bool isReady() const { return gun_ && next_ >= total_; }

    // Another gun: its slots at once, and what fits them a few thousand things per frame.
    void frame(const Now& n) {
        if (n.ms > awake_) return;
        if (n.ms >= nextGun_) {
            nextGun_ = n.ms + 200;
            const uint32_t now = player::weaponInHand();
            if ((now != gun_ || (now && !slots_ && frameNow(n))) && !change.isBusy()) take(n, now);
        }
        const Things all = things();
        for (int i = 0; gun_ && i < 3000 && next_ < all.count; i++, next_++) add(all.first + static_cast<uint64_t>(next_) * thingSize);
        if (gun_ && next_ >= all.count && total_ != all.count) {
            total_ = all.count;
            if (!has(kind_)) spinKind(1);
            report("gun workshop: parts that fit ", "", count_);
        }
    }
    bool isOn() const { return nowMs() <= awake_; }
    void wake() { awake_ = nowMs() + 2000; }

    void spinKind(int by) {
        for (int i = 0; i < slots_; i++) {
            kind_ = (kind_ + by + slots_) % slots_;
            if (has(kind_)) return;
        }
    }
    void tellKind(Text& out) const {
        if (!gun_) return void(out << "take a gun in your hands");
        if (!isReady()) return void(out << "looking");
        if (!count_) return void(out << "nothing fits this one");
        out << tr(label_[kind_]);
        int before = 0, same = 0; // two slots for the same: with a number
        for (int i = 0; i < slots_; i++)
            if (has(i) && equal(label_[i], label_[kind_])) same++, before += i < kind_;
        if (same > 1) out << ' ' << before + 1;
    }
    void tellPart(const Now& n, Text& out) const {
        if (!isReady() || !count_) return void(out << "-");
        const uint32_t on = wished(n);
        int now = 0, all = 0;
        eachFit([&](uint32_t part) { if (all++; part == on) now = all; });
        if (!on) return void(out << "nothing");
        const char* const name = nameOf(on);
        out << (*name ? name : tr(label_[kind_]));
        out << ", " << now << " / " << all;
    }
    // The next one that fits, or nothing at all where a gun can do without.
    void spinPart(const Now& n, int by) {
        if (!isReady() || !count_) return;
        const uint32_t on = wished(n);
        int now = 0, all = 0;
        eachFit([&](uint32_t part) { if (all++; part == on) now = all; });
        const int first = isOptional_ >> kind_ & 1 ? 0 : 1, places = all + 1 - first;
        now = first + ((now - first + by) % places + places) % places;
        uint32_t next = 0;
        all = 0;
        eachFit([&](uint32_t part) { if (++all == now) next = part; });
        wish_ = {slot_[kind_], next}, hasWish_ = true;
    }
    void takeOff(const Now& n) {
        if (!isReady() || !count_) return;
        if (!(isOptional_ >> kind_ & 1)) return say(label_[kind_], "it needs one");
        if (!wished(n)) return say(label_[kind_], "nothing on it");
        wish_ = {slot_[kind_], 0}, hasWish_ = true;
    }
    void work(const Now& n) { // whatever was chosen last goes on, once the one before is done
        if (!hasWish_ || change.isBusy()) return;
        hasWish_ = false, keep(n), change.ask(n, gun_, &wish_, 1);
    }
    void undo(const Now& n) {
        const Before* const b = before();
        const uint64_t frame = frameNow(n);
        if (!b || !frame) return say("Gun workshop", "nothing was changed yet");
        if (change.isBusy()) return say("Gun workshop", "one moment");
        static Wish wishes[mostSlots];
        for (int i = 0; i < slots_; i++) {
            wishes[i] = {slot_[i], 0};
            for (int k = 0; k < b->count; k++)
                if (b->part[k].slot == slot_[i]) wishes[i].part = b->part[k].part;
        }
        hasWish_ = false, change.ask(n, gun_, wishes, slots_);
        say("Gun workshop", "as before");
    }
    void film(const Now& n) const {
        if (!player::gunCamera || n.car || n.velocity.flat() > 1) return;
        const Vec middle = n.place + Vec{0, 0, 0.35f}, way = n.body.forward(), right = {way.y, -way.x, 0};
        Vec eye = middle + way * 0.9f + right * 0.7f + Vec{0, 0, 0.15f}, hit;
        if (lineHits(middle, eye, 1, n.player, hit)) return;
        world::watch(n.player, eye, 5000, 0.35f);
    }
    void forget() { gun_ = 0, hasWish_ = false, awake_ = 0; }

private:
    struct Fit { uint32_t part; uint8_t kind; };
    struct Before { uint32_t gun; int count; Wish part[mostSlots]; };

    static bool equal(const char* a, const char* b) {
        while (*a && *a == *b) a++, b++;
        return *a == *b;
    }
    // Looked up when it is another part, and now and then: the game loads and drops its texts.
    static const char* nameOf(uint32_t part) {
        static uint32_t last;
        static uint64_t until;
        static char name[72];
        if (part == last && nowMs() < until) return name;
        last = part, until = nowMs() + 1000;
        Text t(name);
        if (const char* const is = textOf(part, nameOfThing)) {
            t << is;
            if (const char* const how = textOf(part, coating)) t << ' ' << how;
        }
        return name;
    }
    bool has(int kind) const {
        for (int i = 0; i < count_; i++)
            if (fit_[i].kind == kind) return true;
        return false;
    }
    template <class Look> void eachFit(Look look) const {
        for (int i = 0; i < count_; i++)
            if (fit_[i].kind == kind_) look(fit_[i].part);
    }
    uint64_t frameNow(const Now& n) const {
        const uint64_t inventory = gun_ ? inventoryOf(n.body) : 0;
        return inventory ? frameOf(inventory, gun_) : 0;
    }
    // What is on it, or what was chosen a moment ago and is on its way.
    uint32_t wished(const Now& n) const {
        if (hasWish_ && wish_.slot == slot_[kind_]) return wish_.part;
        if (change.isBusy() && wish_.slot == slot_[kind_]) return wish_.part;
        const uint64_t frame = frameNow(n), part = frame ? inSlot(frame, slot_[kind_]) : 0;
        return part ? idOf(part) : 0;
    }
    void take(const Now& n, uint32_t gun) {
        gun_ = 0, slots_ = count_ = kind_ = 0, next_ = 0, total_ = 0xffffffff, isOptional_ = 0, hasWish_ = false;
        if (!gun) return;
        const uint64_t inventory = inventoryOf(n.body), frame = inventory ? frameOf(inventory, gun) : 0;
        gun_ = gun;
        if (!frame) return; // a knife, or a gun that always stays the way it is
        uint32_t count;
        const uint64_t first = list(typeOf(idOf(frame)), 0x18, 0x20, count, mostSlots);
        for (uint32_t i = 0; i < count; i++) {
            slot_[slots_] = at<uint32_t>(first + 12ull * i), label_[slots_] = nullptr;
            for (const Known& k : lookSlots)
                if (k.key == slot_[slots_]) label_[slots_] = k.name;
            slots_++;
        }
    }
    void add(uint64_t thing) {
        const uint32_t group = at<uint32_t>(thing + 0x18);
        if (group != attachment && group != look) return;
        uint32_t places;
        const uint64_t first = list(at<uint64_t>(thing + 8), 0x28, 0x30, places, 64);
        for (uint32_t i = 0; i < places; i++) {
            const uint32_t slot = at<uint32_t>(first + 8ull * i);
            for (int k = 0; k < slots_ && count_ < size(fit_); k++) {
                if (slot_[k] != slot) continue;
                fit_[count_++] = {at<uint32_t>(thing), static_cast<uint8_t>(k)};
                name(k, thing, group);
            }
        }
    }
    void name(int kind, uint64_t thing, uint32_t group) {
        uint32_t count;
        const uint64_t first = list(thing, 0x38, 0x40, count, 64);
        int best = size(tags);
        if (group == look) isOptional_ |= 1ull << kind;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t tag = at<uint32_t>(first + 8ull * i);
            if (tag == canBeOff) isOptional_ |= 1ull << kind;
            for (int t = 0; t < best; t++)
                if (tags[t].key == tag) best = t;
        }
        if (!label_[kind]) label_[kind] = group == look ? "Special look" : best < size(tags) ? tags[best].name : "Other part";
    }
    // How the gun was before anything was changed on it, for the last few guns.
    const Before* before() const {
        for (const Before& b : before_)
            if (gun_ && b.gun == gun_) return &b;
        return nullptr;
    }
    void keep(const Now& n) {
        const uint64_t frame = frameNow(n);
        if (!frame || before()) return;
        Before& b = before_[oldest_++ % size(before_)];
        b.gun = gun_, b.count = 0;
        eachInside(frame, [&](uint64_t part) { if (b.count < mostSlots) b.part[b.count++] = {slotOf(part), idOf(part)}; });
    }

    uint32_t gun_ = 0, slot_[mostSlots] = {}, next_ = 0, total_ = 0xffffffff;
    const char* label_[mostSlots] = {};
    int slots_ = 0, count_ = 0, kind_ = 0;
    uint64_t isOptional_ = 0, awake_ = 0, nextGun_ = 0;
    Fit fit_[2048] = {};
    Wish wish_ = {};
    bool hasWish_ = false;
    Before before_[8] = {};
    unsigned oldest_ = 0;
};
constinit Bench bench = {};

bool mayWork() {
    const Now& n = powers::now();
    if (n.isDead || n.inScene) return say("Gun workshop", "not right now"), false;
    if (n.car) return say("Gun workshop", "get out of the vehicle first"), false;
    if (!bench.isReady()) return say("Gun workshop", bench.gun() ? "one moment" : "take a gun in your hands"), false;
    return true;
}

}

const Power gunsmithPower = {"Gun workshop", [] { return bench.isOn() || change.isBusy(); },
                             [](const Now& n) {
                                 if (n.isDead || n.inScene || !n.body) return bench.forget(), change.forget();
                                 change.frame(n), bench.frame(n), bench.work(n);
                             },
                             [] { return bench.forget(), change.forget(), true; }};

// The page is open as long as its rows are asked for their text.
void player::tellGunKind(int, Text& out) { bench.wake(), bench.tellKind(out); }
void player::tellGunPart(int, Text& out) { bench.wake(), bench.tellPart(powers::now(), out); }
void player::spinGunKind(int, int by) {
    if (mayWork()) bench.spinKind(by), bench.film(powers::now());
}
void player::spinGunPart(int, int by) {
    if (mayWork()) bench.spinPart(powers::now(), by), bench.film(powers::now());
}
void player::takeGunPartOff() {
    if (mayWork()) bench.takeOff(powers::now()), bench.film(powers::now());
}
void player::undoGun() {
    if (mayWork()) bench.undo(powers::now());
}

}
