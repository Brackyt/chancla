#include "make.h"

#include "menu.h"

namespace chancla {

namespace {

constexpr int mostOrders = 40, mostPeople = 50;
constinit Order orders[mostOrders] = {};
int first, count;
const char* problem_ = "";
constinit Made<mostPeople> crowd = {};

struct Outfit {
    uint64_t id;
    uint32_t variant;
};
struct Zeros64 { uint64_t v[8]; };
struct Zeros128 { uint64_t v[16]; };

// One order on its way.
class Work {
public:
    bool isBusy() const { return step_ != Step::Idle; }

    void begin(const Order& o) {
        order_ = o;
        step_ = Step::Model;
        since_ = nowMs();
        asked_ = hasOutfit_ = isCancelled_ = false;
        number_ = 0, askedAt_ = 0;
        if (!native<bool>(Fact::ModelExists, o.model)) return fail("not in this version of the game");
        if (o.kind == Kind::Person && crowd.count >= mostPeople) crowd.forgetLost();
        if (o.kind == Kind::Person && crowd.count >= mostPeople) return fail("enough people are here already");
        native(Fact::ModelAsk, o.model, false);
        asked_ = true;
    }

    void frame() {
        constexpr uint64_t patience = 10000;
        if (nowMs() - since_ > patience) return fail("the game did not answer");
        switch (step_) {
        case Step::Idle: return;
        case Step::Model:
            if (!native<bool>(Fact::ModelLoaded, order_.model)) return;
            if (order_.kind == Kind::Person && !askOutfit()) return fail("no clothes for this one");
            step_ = Step::Create;
            [[fallthrough]];
        case Step::Create:
            if (order_.kind == Kind::Person && !native<bool>(Fact::OutfitLoaded, outfit_.id, static_cast<int>(outfit_.variant))) return;
            return create();
        case Step::Appear:
            if (const Handle h = find()) return finish(h);
        }
    }

    // Before it is made it simply ends. After that it has to come first, and then goes away at once.
    void cancel(void (*done)(Handle, int)) {
        if (!isBusy() || order_.done != done) return;
        step_ == Step::Appear ? void(isCancelled_ = true) : end();
    }

private:
    enum class Step { Idle, Model, Create, Appear };
    static constexpr int mostTwins = 512;

    void create() {
        if (order_.kind == Kind::Car) return createCar();
        if (order_.kind == Kind::Object) return createObject();
        const Handle h = createPerson();
        h ? finish(h) : fail("the game refused");
    }

    void createCar() {
        alignas(32) static uint8_t request[0xb0], callbacks[0x60];
        clear(request), clear(callbacks);
        put(request, 0x00, order_.model);
        put(request, 0x1c, -1);
        put(request, 0x20, order_.place.x), put(request, 0x24, order_.place.y), put(request, 0x28, order_.place.z);
        put(request, 0x30, order_.heading);
        put(request, 0x3a, uint8_t{1}), put(request, 0x45, uint8_t{1});
        put(request, 0x54, 3.0f);
        if (order_.look && !vary(request)) {
            if (!askedAt_) askedAt_ = nowMs();
            if (nowMs() - askedAt_ < 1000) return; // the game may not know them yet
            report("variation: none for this vehicle");
        }
        remember();
        int32_t status = 0;
        const Calling calling(Fact::CarMake);
        const int32_t number = routine<int32_t(const void*, const void*, int32_t*)>(Fact::CarMake)(request, callbacks, &status);
        if (status == 1) return; // busy: again in the next frame
        if (status != 5 || number == -1) return fail("the game refused, too many vehicles?");
        number_ = static_cast<uint32_t>(number);
        step_ = Step::Appear, madeAt_ = nowMs();
    }

    // The variation takes the place of the model, and up to two more come with it.
    bool vary(uint8_t (&request)[0xb0]) {
        if (!have<Fact::VariationFits, Fact::VariationWhole>()) return false;
        const CarLook& l = *order_.look;
        const uint32_t mains[] = {l.own, l.clean, l.used, l.plain};
        uint32_t main = 0;
        for (const uint32_t one : mains)
            if (!main && one && native<bool>(Fact::VariationFits, order_.model, one) && native<bool>(Fact::VariationWhole, one)) main = one;
        if (!main) return false;
        static uint32_t more[1];
        put(request, 0x00, static_cast<uint64_t>(main)), put(request, 0x47, uint8_t{1});
        if (main != l.own) put(request, 0x18, l.own);
        if (main == l.plain) more[0] = l.clean, put(request, 0x5c, 1u), put(request, 0x60, static_cast<const void*>(more));
        return true;
    }

    void createObject() {
        const uint64_t queue = game<uint64_t>(Fact::ThingQueue);
        if (!isPointer(queue)) return fail("the game is not ready");
        if (at<uint32_t>(queue + 0x18) == at<uint32_t>(queue + 0x1c)) return; // full
        alignas(32) static uint8_t options[0xd0], result[32];
        clear(options), clear(result);
        const Vec flat = ahead(order_.heading), right = beside(order_.heading);
        const float c = cosine(order_.pitch), s = sine(order_.pitch);
        const Vec forward = {flat.x * c, flat.y * c, s}, up = {-flat.x * s, -flat.y * s, c};
        Vec place = order_.place;
        place.w = place.x;
        put(options, 0x10, right), put(options, 0x20, forward), put(options, 0x30, up), put(options, 0x40, place);
        put(options, 0x50, uint8_t{2});
        put(options, 0x54, 0x3fffffu), put(options, 0x58, 0xffffffffu), put(options, 0x5c, 0x3fffffu);
        put(options, 0x60, order_.model);
        put(options, 0x68, uint64_t{0x1ffff});
        put(options, 0x70, 5u), put(options, 0x78, 1.0f);
        uint32_t script = 0;
        routine<void(uint32_t*)>(Fact::ScriptNumber)(&script);
        put(options, 0x7c, script);
        put(options, 0x88, ~0ull), put(options, 0x90, ~0ull), put(options, 0x98, 0xdffffffffull);
        put(options, 0xa1, uint8_t{0x21}), put(options, 0xa2, uint8_t{8}), put(options, 0xb8, uint16_t{1});
        remember();
        const Calling calling(Fact::ThingMake);
        using Make = int(uint64_t, const void*, uint64_t, void*, void*, Zeros128);
        if (routine<Make>(Fact::ThingMake)(queue, options, 0, options + 0xc0, result, Zeros128{}) < 0) return fail("the game refused");
        step_ = Step::Appear, madeAt_ = nowMs();
    }

    bool askOutfit() {
        outfit_ = routine<Outfit(uint64_t, uint32_t)>(Fact::OutfitFind)(order_.model, 0);
        if (!outfit_.id) return false;
        alignas(16) static uint8_t result[64];
        clear(result);
        routine<void(const Outfit*, int, void*, Zeros64)>(Fact::OutfitLoad)(&outfit_, 0, result, Zeros64{});
        return hasOutfit_ = true;
    }

    Handle createPerson() {
        const uint32_t place = placeInList(order_.model);
        if (place == nowhere) return {};
        alignas(32) static uint8_t options[0x400];
        clear(options);
        const Vec forward = ahead(order_.heading), right = beside(order_.heading), up = {0, 0, 1};
        put(options, 0x00, uint16_t{1}), put(options, 0x04, 7u), put(options, 0x08, uint16_t{6}), put(options, 0x0c, place);
        put(options, 0x10, right), put(options, 0x20, forward), put(options, 0x30, up), put(options, 0x40, order_.place + Vec{0, 0, 1});
        put(options, 0x54, outfit_.id), put(options, 0x5c, outfit_.variant);
        put(options, 0x64, uint8_t{1}), put(options, 0x69, uint8_t{1});
        put(options, 0x78, 0xdffffffffull), put(options, 0xa4, 0x10u), put(options, 0x10c, 0x1ffffu), put(options, 0x128, 0xffffffff0001ffffull);
        put(options, 0x15c, 0x1ffffu), put(options, 0x164, 0x1ffffu), put(options, 0x168, 0xffffffffu);
        const Calling calling(Fact::PersonMake);
        const uint64_t object = routine<uint64_t(const void*)>(Fact::PersonMake)(options);
        if (!object) return {};
        using Put = void(uint64_t, uint32_t, bool, uint64_t, int, int, bool, bool, bool);
        routine<Put>(Fact::PersonPlace)(object, game<uint32_t>(Fact::OutsideRoom), false, 0, 0, -1, false, false, false);
        const Handle h = handleOf(Thing(object));
        if (h) crowd.add(h);
        return h;
    }

    // The game's own table from the name of a model to its place in the list of models.
    static constexpr uint32_t nowhere = 0x3fffff;
    static uint32_t placeInList(uint64_t key) {
        const uint64_t table = live(Fact::ModelPlaces);
        const uint32_t buckets = at<uint32_t>(table);
        if (!buckets) return nowhere;
        const uint64_t b = table + 4 + 0x58 * (key % buckets);
        const auto pointer = [&](uint64_t o) { uint64_t p; __builtin_memcpy(&p, reinterpret_cast<const void*>(b + o), 8); return p; };
        const uint32_t n = at<uint32_t>(b + 4), gone = at<uint32_t>(b + 0x24);
        for (uint64_t i = 0; i < n && i < 4096; i++) {
            if (at<uint64_t>(pointer(8) + 8 * i) != key) continue;
            const uint32_t place = at<uint32_t>(pointer(0x18) + 4 * i) & nowhere;
            for (uint64_t k = 0; k < gone && k < 4096; k++)
                if ((at<uint32_t>(pointer(0x28) + 4 * k) & nowhere) == place) return nowhere;
            return place;
        }
        return nowhere;
    }

    // Which ones of this model are there already, wherever in the list, so that a new one can be told from them.
    void remember() {
        if (order_.kind == Kind::Person) return;
        const Things all(order_.kind);
        twins_ = 0;
        for (int i = 0; i < all.slots() && twins_ < mostTwins; i++)
            if (const Thing t = all[i]; t && t.model() == order_.model) twin_[twins_++] = t.id();
    }
    bool wasThere(uint32_t id) const {
        for (int i = 0; i < twins_; i++)
            if (twin_[i] == id) return true;
        return false;
    }
    Handle find() {
        // Where it was ordered. After a moment farther away too: something may have moved it before we looked, as after a scene.
        const float close = nowMs() - madeAt_ < 2000 ? 12 : 120;
        const Things all(order_.kind);
        if (number_) {
            const Thing t = all.byId(number_);
            if (t && t.model() == order_.model) return handleOf(t);
        }
        Thing best;
        float least_ = close;
        for (int i = 0; i < all.slots(); i++) {
            const Thing t = all[i];
            if (!t || t.model() != order_.model || wasThere(t.id())) continue;
            if (const float far = (t.place() - order_.place).size(); far < least_) best = t, least_ = far;
        }
        return handleOf(best);
    }

    void finish(Handle h) {
        if (h && order_.kind != Kind::Person) keep(h);
        end();
        if (isCancelled_) return remove(h);
        if (order_.done) order_.done(h, order_.tag);
    }
    void fail(const char* why) {
        if (isCancelled_) return end();
        problem_ = why;
        static constexpr const char* codes[] = {"", "", "V1", "P1", "O1"};
        problem(codes[static_cast<int>(order_.kind)], "Bringing", why);
        end();
        if (order_.done) order_.done({}, order_.tag);
    }
    void end() {
        if (hasOutfit_) routine<void(const Outfit*)>(Fact::OutfitFree)(&outfit_);
        if (asked_) native(Fact::ModelFree, order_.model, false);
        hasOutfit_ = asked_ = false;
        step_ = Step::Idle;
    }

    template <uint32_t n> static void clear(uint8_t (&room)[n]) { __builtin_memset(room, 0, n); }
    template <class T> static void put(uint8_t* to, uint32_t place, T value) { __builtin_memcpy(to + place, &value, sizeof value); }

    Order order_ = {};
    Step step_ = Step::Idle;
    uint64_t since_ = 0, askedAt_ = 0, madeAt_ = 0;
    bool asked_ = false, hasOutfit_ = false, isCancelled_ = false;
    Outfit outfit_ = {};
    uint32_t number_ = 0, twin_[mostTwins] = {};
    int twins_ = 0;
};
constinit Work work = {};

bool canMake(Kind kind) {
    if (!have<Fact::ModelExists, Fact::ModelAsk, Fact::ModelLoaded, Fact::ModelFree>()) return false;
    if (kind == Kind::Car) return known(Fact::CarMake);
    if (kind == Kind::Object) return have<Fact::ThingMake, Fact::ThingQueue>();
    return have<Fact::OutfitFind, Fact::OutfitLoad, Fact::OutfitFree, Fact::OutfitLoaded, Fact::PersonMake, Fact::PersonPlace, Fact::ModelPlaces, Fact::OutsideRoom>();
}

void frame(const Now&) {
    if (!work.isBusy() && count > 0) {
        const Order next = orders[first];
        first = (first + 1) % mostOrders, count--;
        work.begin(next);
    } else if (work.isBusy()) {
        work.frame();
    }
}

bool stop() {
    // Whoever waits for them hears that they do not come.
    const int from = first, all = count;
    first = (first + count) % mostOrders, count = 0;
    for (int i = 0; i < all; i++)
        if (const Order o = orders[(from + i) % mostOrders]; o.done) o.done({}, o.tag);
    if (work.isBusy()) work.frame();
    return !work.isBusy();
}

}

const Power spawnPower = {"Spawning", [] { return count > 0 || work.isBusy(); }, frame, stop};

bool maker::add(const Order& order) {
    if (!canMake(order.kind)) return problem_ = "not in this game version", false;
    if (count == mostOrders) return problem_ = "too many are waiting", false;
    orders[(first + count++) % mostOrders] = order;
    return true;
}
int maker::waiting() { return count + work.isBusy(); }
void maker::cancel(void (*done)(Handle, int)) {
    int kept = 0;
    for (int i = 0; i < count; i++) {
        const Order o = orders[(first + i) % mostOrders];
        if (o.done != done) orders[(first + kept++) % mostOrders] = o;
    }
    count = kept;
    work.cancel(done);
}
const char* maker::lastProblem() { return problem_; }
int maker::madePeople() {
    crowd.forgetLost();
    return crowd.count;
}

}
