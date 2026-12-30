// What a vehicle wears: paint, parts, lights, height. Everything is a part with a number, and a slot that it goes into.
#include "cars.h"
#include "menu.h"
#include "tables.h"
#include "world.h"

namespace chancla {

namespace {

bool isPlace(uint64_t p) { return p >= 0x10000 && p < 0x900000000000 && p % 4 == 0; }

// The game's lists of parts, and of what fits which vehicle.
uint64_t assetOf(Fact table, uint32_t id) {
    const uint64_t list = game<uint64_t>(table), base = game<uint64_t>(Fact::AssetBase);
    if (!isPointer(list) || !isPlace(base) || !id) return 0;
    const uint32_t count = at<uint32_t>(list + 0x14);
    const uint64_t offsets = at<uint64_t>(list + 0x18);
    if (!isPlace(offsets) || count > 200000) return 0;
    const auto asset = [&](uint32_t i) { const uint32_t o = at<uint32_t>(offsets + 4ull * i); return o ? base + o : 0; };
    const bool isSorted = at<uint8_t>(list + 0x20) == 1 && at<uint8_t>(list + 0x21) != 1;
    if (isSorted) {
        uint32_t low = 0, high = count;
        while (low < high) {
            uint32_t middle = (low + high) / 2, k = middle;
            while (k < high && !asset(k)) k++;
            if (k == high) { high = middle; continue; }
            const uint32_t here = at<uint32_t>(asset(k) + 0x1c);
            if (here == id) return asset(k);
            if (here < id) low = k + 1;
            else high = middle;
        }
        return 0;
    }
    for (uint32_t i = 0; i < count; i++)
        if (const uint64_t a = asset(i); a && at<uint32_t>(a + 0x1c) == id) return a;
    return 0;
}

uint32_t slotOf(uint64_t asset) {
    if (!isPointer(asset) || at<uint8_t>(asset + 0x19) != 1) return 0;
    const uint64_t data = at<uint64_t>(asset + 0x10);
    return isPlace(data) ? at<uint32_t>(data + 0xc) : 0;
}

uint64_t wornBy(Handle car) {
    const Thing t = thingOf(car);
    const uint64_t worn = t && known(Fact::WornParts) ? routine<uint64_t(uint32_t)>(Fact::WornParts)(t.id()) : 0;
    return isPointer(worn) && at<uint32_t>(worn + 0x304) <= 1024 && isPlace(at<uint64_t>(worn + 0x308)) ? worn : 0;
}

template <class Look> void eachWorn(Handle car, Look look) {
    const uint64_t worn = wornBy(car);
    if (!worn) return;
    const uint32_t count = at<uint32_t>(worn + 0x304);
    const uint64_t list = at<uint64_t>(worn + 0x308);
    for (uint32_t i = 0; i < count; i++)
        if (const uint64_t asset = at<uint64_t>(list + 8ull * i); isPointer(asset)) look(asset);
}

uint32_t wornIn(Handle car, uint32_t slot) {
    uint32_t id = 0;
    eachWorn(car, [&](uint64_t asset) { if (slotOf(asset) == slot) id = at<uint32_t>(asset + 0x1c); });
    return id;
}

void putOn(Handle car, uint32_t part) { native(Fact::CarPartOn, car, part); }
void takeOff(Handle car, uint32_t part) { if (part) native(Fact::CarPartOff, car, part); }

// Lists of pointers and of numbers inside the game's description of what fits.
struct List {
    uint64_t at_;
    uint32_t count;
    List(uint64_t holder, uint64_t countPlace) {
        at_ = isPlace(holder) ? at<uint64_t>(holder + countPlace + 4) : 0;
        count = isPlace(at_) ? at<uint32_t>(holder + countPlace) : 0;
        if (count > 4096) count = 0;
    }
    uint64_t pointer(uint32_t i) const { return at<uint64_t>(at_ + 8ull * i); }
    uint32_t number(uint32_t i) const { return at<uint32_t>(at_ + 4ull * i); }
    bool has(uint32_t n) const {
        for (uint32_t i = 0; i < count; i++)
            if (number(i) == n) return true;
        return false;
    }
};

// The ready-made look of a vehicle has a list of parts, which are not among those that were put on. Only when it names
// one single part for a slot is that surely the one that is to be seen.
uint32_t cameWith(Handle car, uint32_t slot) {
    const uint64_t worn = wornBy(car), kit = worn ? assetOf(Fact::KitTable, at<uint32_t>(worn + 0x2e0)) : 0, data = isPlace(kit) ? at<uint64_t>(kit + 0x10) : 0;
    const uint64_t list = isPlace(data) ? at<uint64_t>(data + 0x30) : 0;
    const uint32_t count = isPlace(list) ? at<uint32_t>(data + 0x28) : 0;
    uint32_t one = 0;
    for (uint32_t i = 0; count <= 1024 && i < count; i++) {
        const uint32_t id = at<uint32_t>(list + 4ull * i);
        if (id == one || slotOf(assetOf(Fact::PartTable, id)) != slot) continue;
        if (one) return 0;
        one = id;
    }
    return one;
}

struct Fitting {
    static constexpr int most = 96;
    uint32_t carId = 0, slot = 0, own = 0, part[most]; // own: what the vehicle came with
    int count = 0;

    void look(Handle car, uint32_t forSlot) {
        const Thing t = thingOf(car);
        const uint32_t id = t ? t.id() : 0;
        if (id == carId && slot == forSlot) return;
        carId = id, slot = forSlot, count = 0, own = cameWith(car, slot);
        const uint64_t worn = wornBy(car), kit = worn ? assetOf(Fact::KitTable, at<uint32_t>(worn + 0x2e0)) : 0;
        if (!kit) return;
        const auto data = [](uint64_t asset) { return isPlace(asset) ? at<uint64_t>(asset + 0x10) : 0; };
        const auto takeSet = [&](uint64_t set) {
            if (!List(data(set), 0x14).has(slot)) return;
            const List ids(data(set), 0x24);
            for (uint32_t i = 0; i < ids.count; i++) add(ids.number(i));
        };
        const List groups(kit, 0x4c), own(kit, 0x5c);
        for (uint32_t g = 0; g < groups.count; g++) {
            if (!List(data(groups.pointer(g)), 0x14).has(slot)) continue;
            const List sets(groups.pointer(g), 0x2c);
            for (uint32_t s = 0; s < sets.count; s++) takeSet(sets.pointer(s));
        }
        for (uint32_t s = 0; s < own.count; s++) takeSet(own.pointer(s));
    }

private:
    void add(uint32_t id) {
        for (int i = 0; i < count; i++)
            if (part[i] == id) return;
        if (count < most && slotOf(assetOf(Fact::PartTable, id)) == slot) part[count++] = id;
    }
};
constinit Fitting fitting = {};

enum Seen : uint8_t { Front, Back, Side, Above, Corner, Inside };
constexpr struct { const char* name; uint32_t slot; Seen seen; } kinds[] = {
    {"Body kit", 0x9bbfb64c, Corner}, {"Front bumper", 0xe7a4b1f5, Front}, {"Rear bumper", 0x8d48fd33, Back}, {"Splitter", 0x473ddc0c, Front}, {"Skirts", 0xa0e3ab7f, Side}, {"Diffuser", 0xe646752c, Back},
    {"Bonnet", 0x659da09b, Front}, {"Grill", 0xf7df3bd4, Front}, {"Wings", 0xef9f3dc2, Corner}, {"Mirrors", 0x170c3d78, Corner}, {"Roof", 0xbc96a7e5, Above}, {"Roof extras", 0xff4fb4a6, Above},
    {"Spoiler", 0x8cb81681, Back}, {"Boot", 0xb55e9119, Back}, {"Exhaust", 0x80116e55, Back}, {"Rims", 0x5fbd8e4d, Side}, {"Tyres", 0x90c4ff07, Side}, {"Brake discs", 0x814a6407, Side},
    {"Calipers", 0xe2f7859b, Side}, {"Livery", 0x805d8f10, Side}, {"Window tint", 0x84fc20a8, Side}, {"Headlights", 0xdba01671, Front}, {"Horn", 0x3e34681f, Corner}, {"Engine", 0x1324c9da, Front},
    {"Suspension", 0xe6de018f, Side}, {"Seats", 0xf977af0d, Inside}, {"Steering wheel", 0x74d5e091, Inside}, {"Roll cage", 0x75705483, Inside}, {"Bull bars", 0x7057084c, Front}, {"Handlebars", 0xf28477ce, Corner}};

constexpr uint32_t colours[27][3][2] = {
    {{0x28fca27b, 0x846cae06}, {0x7f7b63bb, 0x287c4416}, {0x1207b54a, 0xcfe696c5}}, {{0x79b22037, 0xec303b62}, {0xfaa46813, 0x16bffa1c}, {0x6f3318e6, 0xab597d7d}},
    {{0x7d045893, 0x481d6046}, {0x9194bd4b, 0xd80553ee}, {0xdee184d4, 0x01bd462d}}, {{0x2d25e1b9, 0x3ffc14c0}, {0x2a66bb19, 0xf55604c5}, {0xfb481c27, 0xa4f27d18}},
    {{0x830cdbd4, 0x09a0f57c}, {0xabb93093, 0x28b08b44}, {0x2d20c308, 0xe813d5b0}}, {{0xcaca54a9, 0x16da363c}, {0x1ba21fee, 0x9f19eb3f}, {0x0bd148b8, 0xe58e847d}},
    {{0x2d25cf76, 0x0f9f4578}, {0x2639585a, 0x53c8d0a3}, {0x9d590c01, 0xcfbbfc00}}, {{0x4ffaa0c6, 0xcc3d49aa}, {0xde5f4daf, 0x7f64d624}, {0x948e42fb, 0x23929c55}},
    {{0xc96a60a8, 0x595afe65}, {0x3ae00a85, 0x631c7d41}, {0xe9cbc7a0, 0xaf34a743}}, {{0x360cc493, 0x615171dc}, {0x38edd550, 0xb2ae679f}, {0x41e31298, 0x65f27ff6}},
    {{0x492dc765, 0xc5cbc48d}, {0x8ff9c316, 0x0c0cbb10}, {0xa7f98152, 0x6f9f3343}}, {{0x666809c5, 0x143cc79c}, {0x824ce3fb, 0xa387b615}, {0x446817d4, 0x13107b2b}},
    {{0xcd483452, 0xd063ced8}, {0x7d72166d, 0x26c65390}, {0x82b443e2, 0xd9359958}}, {{0x56af9f80, 0x3cfc8fd0}, {0xe3b32568, 0x64b61fb8}, {0xd3a5ff32, 0xbe9d1cae}},
    {{0x40e07cac, 0x19bd9a77}, {0x3ccb9b04, 0x926f0e42}, {0x824745fc, 0x8ddd1490}}, {{0x7ae9878c, 0x6d0e5c30}, {0xc10ba4ac, 0xd398709a}, {0x5d9dbd0b, 0xad174a74}},
    {{0xbf536a49, 0x1bab7252}, {0x5fa909bf, 0xac499a0a}, {0xfdcfc205, 0xba1cce2d}}, {{0x2548eab1, 0x0b44e75a}, {0xde767feb, 0x64440913}, {0x374ded92, 0xc3848081}},
    {{0xe72ba734, 0x5ce34825}, {0x341451de, 0x3094eb91}, {0x8d40d5d0, 0xa973851e}}, {{0x634dfb92, 0xad53a3fa}, {0x82adaf7a, 0x51e11e6f}, {0x4ef2ab88, 0x3c3a28b1}},
    {{0xf7fc7cc2, 0x90cb6b55}, {0xa6a01a37, 0x9ad58612}, {0x16ee696f, 0xd77c75ad}}, {{0x086171a9, 0x36e4cb68}, {0x5d1059c8, 0x23525f0a}, {0xb51c9ee9, 0xe9790625}},
    {{0xc25df5f3, 0x9054e6c9}, {0x347bf5bc, 0xef3ea761}, {0xa9e6538d, 0x3def5d30}}, {{0x74df1045, 0xfd2d9c72}, {0xb5ce070f, 0x4c19fab1}, {0x27dfafb3, 0x62a07528}},
    {{0xfd191627, 0x31e8a225}, {0x613143f7, 0xe84ef5a2}, {0x26835adb, 0xa8c6fd11}}, {{0xc46c1698, 0x675ff06f}, {0xf6728940, 0x6efce81a}, {0x6876ce1e, 0x45507676}},
    {{0xb40adb77, 0xa51ad223}, {0x65153ed5, 0x3034feda}, {0x95d92f4b, 0xdebfe97e}}};

constexpr uint32_t finishes[7][3] = {{0xfb76ceb1, 0x6fdfbf3f, 0xf33fd98e}, {0x11682522, 0x642a68ca, 0xde2f9a81}, {0x630af3e6, 0xf36e3644, 0xfe2c6d59},
                                     {0xe3f888f4, 0xcdc6cd1e, 0x2cc959a4}, {0x3ec79964, 0x3afa0810, 0x19a3fa89}, {0xb9fdd85a, 0x9edc4db3, 0x14be0963}, {0xd7d4faba, 0xe82e4e98, 0x147395c8}};
constexpr uint32_t neonSlots[3] = {0x52b492a1, 0xd0a6f538, 0x15ceb2aa};
constexpr uint32_t neons[11][3] = {{0x2a18a730, 0x469fdd01, 0x6ca7e944}, {0x3526364f, 0x924557af, 0x2ec0e71f}, {0x43ab09b5, 0x7de955b9, 0x175266e7}, {0x4b582ef5, 0x7f011fa7, 0x3ff528df},
                                   {0x785f13e4, 0x7ea2cfd7, 0x36ab438a}, {0xab153b59, 0x7da1fd65, 0xa1b65bc9}, {0xc2ae7761, 0x0e175337, 0xd680a1a0}, {0xc93e3450, 0x0e648f6f, 0x81764a1e},
                                   {0xd5457b3f, 0xe811a2df, 0xe33799d5}, {0xeab7c4e7, 0x677c080c, 0xadf26b77}, {0xfebad218, 0xc95f128b, 0x592e305f}};

Handle mine(const char* what) {
    const Handle car = powers::now().car;
    if (!car) say(what, "sit in a vehicle first");
    return car;
}

// Parts for height and wheels have names that count: cmn_statmod_ + what + _ + direction + _ + two digits.
uint32_t stepPart(const char* what, const char* down, const char* up, int value) {
    char name[64];
    const int n = value < 0 ? -value : value;
    Text(name) << "cmn_statmod_" << what << '_' << (value < 0 ? down : up) << '_' << n / 10 << n % 10;
    return joaat(name);
}
void step(Handle car, const char* what, const char* slot, const char* down, const char* up, int value) {
    takeOff(car, wornIn(car, joaat(slot)));
    if (value) putOn(car, stepPart(what, down, up, value));
}

const char* nameOfPart(uint32_t id) {
    int low = 0, high = size(tables::partRows);
    while (low < high) {
        const int middle = (low + high) / 2;
        if (tables::partRows[middle].key == id) return tables::pool + tables::partRows[middle].name;
        tables::partRows[middle].key < id ? low = middle + 1 : high = middle;
    }
    return nullptr;
}

// The workshop: one kind of part after another, seen on the vehicle at once.
class Workshop {
public:
    int kind = 1;

    // Which kinds this vehicle has. One is looked up in each frame, or it would stutter.
    void frame(const Now& n) {
        if (n.ms > wakeUntil_ || !n.car || next_ >= size(kinds) || n.carThing.id() != carId_) return;
        finder_.look(n.car, kinds[next_].slot);
        many_[next_++] = finder_.count;
    }
    bool isOn() const { return nowMs() <= wakeUntil_; }
    void wake(const Now& n) {
        wakeUntil_ = n.ms + 15000;
        if (n.carThing.id() == carId_) return;
        carId_ = n.carThing.id(), next_ = 0;
        for (int& m : many_) m = -1;
    }
    void spinKind(int by) {
        for (int i = 0; i < size(kinds); i++) {
            kind = (kind + by + size(kinds)) % size(kinds);
            if (many_[kind]) return; // also when it is not known yet
        }
    }
    void film(const Now& n) const {
        if (!cars::workCamera || !n.car || n.velocity.size() > 1) return;
        const Thing& t = n.carThing;
        const Vec low = t.low(), high = t.high();
        Vec from;
        switch (kinds[kind].seen) {
        case Front: from = {high.x * 0.8f, high.y + 2.6f, high.z + 0.2f}; break;
        case Back: from = {low.x * 0.8f, low.y - 2.6f, high.z + 0.2f}; break;
        case Side: from = {high.x + 3.2f, high.y * 0.3f, high.z * 0.6f}; break;
        case Above: from = {high.x + 1.6f, low.y * 0.3f, high.z + 3}; break;
        case Corner: from = {high.x + 2.4f, high.y + 1.6f, high.z + 0.7f}; break;
        case Inside: return;
        }
        const Vec middle = t.place();
        Vec eye = t.world(from), hit;
        if (lineHits(middle, eye, 1, n.car, hit)) eye = middle + (hit - middle) * 0.85f;
        world::watch(n.car, eye, 5000);
    }
    void note(Handle car) { // before the first change
        if (first_.car == car) return;
        first_.car = car, touched_ = 0;
        if (!cars::copyCar(car, first_.as)) first_ = {};
    }
    // What is in a slot because of us, even when that is nothing.
    void touch(int which) { touched_ |= 1u << which; }
    bool isTouched(Handle car, int which) const { return first_.car == car && touched_ >> which & 1; }
    bool undo(Handle car) {
        if (first_.car != car) return false;
        touched_ = 0;
        const SavedCar& as = first_.as;
        static uint32_t goes[SavedCar::mostParts];
        int count = 0;
        eachWorn(car, [&](uint64_t asset) {
            const uint32_t id = at<uint32_t>(asset + 0x1c);
            bool stays = false;
            for (uint32_t i = 0; i < as.parts; i++) stays = stays || as.part[i] == id;
            if (!stays && count < size(goes)) goes[count++] = id;
        });
        for (int i = 0; i < count; i++) takeOff(car, goes[i]);
        cars::dress(car, as);
        return true;
    }

private:
    uint32_t carId_ = 0;
    int next_ = 0, many_[size(kinds)] = {};
    uint64_t wakeUntil_ = 0;
    Fitting finder_ = {};
    struct { Handle car; SavedCar as; } first_ = {};
    uint32_t touched_ = 0;
    static_assert(size(kinds) <= 32);
};
constinit Workshop workshop = {};

uint64_t restlessUntil;
Handle restless, dressed; // dressed: whose colours and stance the rows show
uint64_t readAt;
bool isOthers() {
    const Handle car = powers::now().car;
    return car && (car != dressed || (readAt && nowMs() > readAt));
}
uint32_t slotOfPart(uint32_t part) { return slotOf(assetOf(Fact::PartTable, part)); }

// Puts the rows of paint, light and stance on what the vehicle has right now. What is none of ours stays at 0.
void readRows(Handle car) {
    using namespace cars;
    readAt = 0;
    const auto which = [&](int count, auto partOf) { // from 1, or 0
        const uint32_t slot = slotOfPart(partOf(0));
        uint32_t on = slot ? wornIn(car, slot) : 0;
        if (slot && !on) on = cameWith(car, slot);
        for (int i = 0; on && i < count; i++)
            if (partOf(i) == on) return i + 1;
        return 0;
    };
    int* const zone[] = {&colour1, &colour2, &colour3};
    for (int z = 0; z < 3; z++) *zone[z] = which(size(colours), [&](int i) { return colours[i][z][0]; });
    finish = which(size(finishes), [](int i) { return finishes[i][0]; });
    neon = which(size(neons), [](int i) { return neons[i][0]; });
    const auto steps = [&](const char* what, const char* slot, const char* down, const char* up, int low, int high) {
        const uint32_t on = wornIn(car, joaat(slot));
        for (int v = low; on && v <= high; v++)
            if (v && stepPart(what, down, up, v) == on) return v;
        return 0;
    };
    height = steps("suspension", "suspension", "lower", "raise", -30, 30);
    wheelSize = steps("wheel_size", "wheel_size", "decrease", "increase", -8, 15);
    rimSize = steps("rim_size", "wheel_rim_size", "decrease", "increase", -15, 20);
    camber = steps("wheel_camber", "wheel_camber", "decrease", "increase", -10, 10);
    width = steps("wheel_spacing", "wheel_spacing", "decrease", "increase", -8, 30);
}
struct Before { Handle car; SavedCar as; };
constinit Before before = {};

}

// A standing vehicle only moves to its new height when it is woken up.
const Power lookPower = {"Body shop", [] { return restlessUntil != 0 || isOthers() || workshop.isOn(); },
                         [](const Now& n) {
                             // The rows show this vehicle, and not what was chosen for the last one.
                             if (isOthers()) dressed = n.car, readRows(n.car);
                             workshop.frame(n);
                             if (exists(restless)) native(Fact::Wake, restless);
                             if (n.ms > restlessUntil) restlessUntil = 0;
                         },
                         [] { return restlessUntil = 0, true; }};

constexpr const char* const cars::colourNames[] = {"Not changed", "Red", "Orange", "Yellow", "Lime", "Green", "Turquoise", "Cyan", "Sky blue", "Blue", "Purple", "Magenta", "Hot pink", "Black",
                                                   "Dark grey", "Grey", "Silver", "White", "Cream", "Beige", "Brown", "Bronze", "Gold", "Dark red", "Dark purple", "Navy blue", "Dark green", "Olive"};
constexpr const char* const cars::finishNames[] = {"Not changed", "Gloss", "Metallic", "Matte", "Satin", "Matte metallic", "Satin metallic", "Chrome"};
constexpr const char* const cars::neonNames[] = {"Off", "White", "Purple", "Blue", "Red", "Hot pink", "Gold", "Cyan", "Orange", "Green", "Yellow", "Mint"};
int cars::workCamera = 1, cars::colour1, cars::colour2, cars::colour3, cars::finish, cars::neon, cars::height, cars::wheelSize, cars::rimSize, cars::camber, cars::width;

void cars::paint(Handle car, int zones, int colour) {
    for (int z = 0; z < 3; z++)
        if (zones >> z & 1) putOn(car, colours[colour % 27][z][0]), putOn(car, colours[colour % 27][z][1]);
}

void cars::notePaint(Handle car) {
    if (before.car == car) return;
    before.car = car;
    if (!copyCar(car, before.as)) before.as = {};
}
void cars::paintAsBefore(Handle car, int zones) {
    if (before.car != car || !exists(car)) return;
    const auto giveBack = [&](uint32_t ours) {
        const uint32_t slot = slotOf(assetOf(Fact::PartTable, ours));
        if (!slot) return;
        for (uint32_t i = 0; i < before.as.parts; i++)
            if (slotOf(assetOf(Fact::PartTable, before.as.part[i])) == slot) return putOn(car, before.as.part[i]);
        takeOff(car, wornIn(car, slot));
    };
    for (int z = 0; z < 3; z++)
        if (zones >> z & 1) giveBack(colours[0][z][0]), giveBack(colours[0][z][1]);
    if (zones & 8)
        for (const uint32_t part : finishes[0]) giveBack(part);
}

void cars::colourChanged() {
    const Handle car = mine("Paint");
    if (!car) return;
    dressed = car, workshop.note(car), notePaint(car);
    // Whatever says "Not changed" has its own back.
    paintAsBefore(car, (colour1 ? 0 : 1) | (colour2 ? 0 : 2) | (colour3 ? 0 : 4) | (finish ? 0 : 8));
    const int all[] = {colour1, colour2, colour3};
    for (int z = 0; z < 3; z++)
        if (all[z]) paint(car, 1 << z, all[z] - 1);
    if (finish)
        for (const uint32_t part : finishes[finish - 1]) putOn(car, part);
}
void cars::finishChanged() {
    colourChanged();
}
void cars::neonChanged() {
    const Handle car = mine("Neon");
    if (!car) return;
    dressed = car, workshop.note(car);
    for (int i = 0; i < 3; i++) neon ? putOn(car, neons[neon - 1][i]) : takeOff(car, wornIn(car, neonSlots[i]));
}
void cars::stanceChanged() {
    const Handle car = mine("Stance");
    if (!car) return;
    dressed = car, workshop.note(car);
    step(car, "suspension", "suspension", "lower", "raise", height);
    step(car, "wheel_size", "wheel_size", "decrease", "increase", wheelSize);
    step(car, "rim_size", "wheel_rim_size", "decrease", "increase", rimSize);
    step(car, "wheel_camber", "wheel_camber", "decrease", "increase", camber);
    step(car, "wheel_spacing", "wheel_spacing", "decrease", "increase", width);
    restless = car, restlessUntil = nowMs() + 1500;
}

// What is to be seen in the slot that is looked at: what was put on, or else what the vehicle came with.
static uint32_t partOn(Handle car, int which) {
    const uint32_t worn = wornIn(car, fitting.slot);
    return worn || workshop.isTouched(car, which) ? worn : fitting.own;
}

void cars::tellPaint(int zone, Text& out) {
    const Handle car = powers::now().car;
    const uint32_t slot = car ? slotOfPart(zone == 3 ? finishes[0][0] : colours[0][zone][0]) : 0;
    if (const char* const name = slot ? nameOfPart(wornIn(car, slot)) : nullptr) out << name;
}

int cars::partKinds() { return size(kinds); }
const char* cars::partKind(int which) { return kinds[which].name; }

void cars::tellPart(int which, Text& out) {
    const Handle car = powers::now().car;
    if (!car) return void(out << "no vehicle");
    fitting.look(car, kinds[which].slot);
    const uint32_t on = partOn(car, which);
    int now = 0;
    for (int i = 0; i < fitting.count; i++)
        if (fitting.part[i] == on) now = i + 1;
    if (!on) return void(out << (fitting.count ? "standard" : "none for it"));
    const char* const name = nameOfPart(on);
    if (name) out << name;
    if (now) out << (name ? ", " : "") << now << " / " << fitting.count;
    else if (!name) out << "one of its own";
}

void cars::spinPart(int which, int by) {
    const Handle car = mine(kinds[which].name);
    if (!car) return;
    workshop.note(car), fitting.look(car, kinds[which].slot);
    if (fitting.count == 0) return;
    const uint32_t worn = wornIn(car, fitting.slot), on = partOn(car, which);
    int now = 0;
    for (int i = 0; i < fitting.count; i++)
        if (fitting.part[i] == on) now = i + 1;
    workshop.touch(which);
    now = (now + by + fitting.count + 1) % (fitting.count + 1);
    takeOff(car, worn);
    if (now) putOn(car, fitting.part[now - 1]);
    constexpr uint32_t rims = 0x5fbd8e4d, rearRims = 0xcd3c05e8;
    if (fitting.slot == rims) takeOff(car, wornIn(car, rearRims)); // or the rear keeps the old ones
}

void cars::spinWork(int, int by) {
    const Now& n = powers::now();
    if (!mine("Workshop")) return;
    workshop.wake(n), workshop.spinKind(by), fitting.look(n.car, kinds[workshop.kind].slot), workshop.film(n);
    char room[100];
    Text t(room);
    t << kinds[workshop.kind].name << ": put on ", t.hex(wornIn(n.car, fitting.slot)), t << ", came with ", t.hex(fitting.own), t << ", fit " << fitting.count;
    report("workshop: ", t.c_str());
}
void cars::tellWork(int, Text& out) { out << tr(kinds[workshop.kind].name); }
void cars::spinWorkPart(int, int by) {
    const Now& n = powers::now();
    if (!mine("Workshop")) return;
    workshop.wake(n), spinPart(workshop.kind, by), workshop.film(n);
    if (!fitting.count) say(kinds[workshop.kind].name, "this vehicle has none");
}
void cars::tellWorkPart(int, Text& out) { tellPart(workshop.kind, out); }
void cars::takeWorkOff() {
    const Now& n = powers::now();
    if (!mine("Workshop")) return;
    const uint32_t worn = wornIn(n.car, kinds[workshop.kind].slot);
    if (!worn) return say(kinds[workshop.kind].name, "nothing on it");
    workshop.wake(n), workshop.note(n.car), workshop.touch(workshop.kind), takeOff(n.car, worn), workshop.film(n);
    say(kinds[workshop.kind].name, "off");
}
void cars::undoWork() {
    const Handle car = mine("Workshop");
    if (!car) return;
    if (!workshop.undo(car)) return say("Workshop", "nothing was changed yet");
    readAt = nowMs() + 300;
    restless = car, restlessUntil = nowMs() + 1500;
    say("Workshop", "as before");
}

bool cars::copyCar(Handle car, SavedCar& out) {
    const Thing t = thingOf(car);
    if (!t) return false;
    SavedCar copy = {};
    copy.model = t.model();
    eachWorn(car, [&](uint64_t asset) { if (copy.parts < SavedCar::mostParts) copy.part[copy.parts++] = at<uint32_t>(asset + 0x1c); });
    out = copy;
    return true;
}

void cars::dress(Handle car, const SavedCar& as) {
    for (uint32_t i = 0; i < as.parts && i < SavedCar::mostParts; i++) {
        bool isWorn = false;
        eachWorn(car, [&](uint64_t asset) { isWorn = isWorn || at<uint32_t>(asset + 0x1c) == as.part[i]; });
        if (!isWorn) putOn(car, as.part[i]);
    }
}

void cars::fullyTuned() {
    const Handle car = mine("Tuning");
    if (!car) return;
    workshop.note(car);
    static constexpr uint32_t best[] = {0xe9c70ed1, 0x03b0dbd7, 0x20d4dd0a, 0x587b20f4}; // brakes, turbo, gearbox, nitro
    for (const uint32_t part : best) putOn(car, part);
    say("Tuning", "brakes, turbo, gearbox, nitro");
}

void cars::repair() {
    if (const Handle car = mine("Repair")) repair(car), say("Repair", "like new");
}
void cars::repair(Handle car) {
    native(Fact::SetInvincible, car, false); // or nothing is repaired
    native(Fact::CarBody, car, 1.0f), native(Fact::CarTank, car, 1.0f);
    for (int i = 0; i < 8; i++) native(Fact::CarTyreFix, car, i);
    native(Fact::CarFix, car);
    native(Fact::CarMotor, car, 1.0f), native(Fact::CarDead, car, false), native(Fact::CarEngine, car, true, true, false);
    native(Fact::CarWash, car);
}
void cars::wash() {
    if (const Handle car = mine("Wash")) native(Fact::CarWash, car), native(Fact::CarDirt, car, 0.0f), say("Wash", "clean");
}
void cars::newPlate() {
    if (const Handle car = mine("Number plate")) native(Fact::CarPlateNew, car), say("Number plate", "a new one");
}
void cars::flip() {
    const Now& n = powers::now();
    if (!mine("Back on the wheels")) return;
    setPlace(n.car, n.carThing.place() + Vec{0, 0, 0.8f});
    turn(n.car, {0, 0, n.heading}, {});
    native(Fact::CarGround, n.car, 1, 0, 0);
    say("Back on the wheels", "done");
}
void cars::allDoors() {
    static bool areOpen;
    const Handle car = mine("Doors");
    if (!car) return;
    areOpen = !areOpen;
    for (int d = 0; d < 6; d++) areOpen ? native(Fact::CarDoorOpen, car, d, false, false) : native(Fact::CarDoorShut, car, d, false);
    say("Doors", areOpen ? "open" : "shut");
}

}
