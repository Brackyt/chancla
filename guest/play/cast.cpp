#include "cast.h"

#include "catalog.h"
#include "tables.h"

namespace chancla {

int cast::asFriend;
constexpr const char* const cast::asNames[] = {"Be them", "A friend", "A bodyguard", "Just there"};

namespace {

constexpr uint64_t lucia = 0x6b13b6b43f959856, jason = 0xfbf1dae41545b75d;
constexpr uint32_t jasonName = 0x072b3ff4;
constexpr uint16_t animals = 10;

struct Outfit {
    uint64_t id;
    uint32_t variant;
};
struct Zeros64 { uint64_t v[8]; };

// Another body, or other clothes: ask for the model, find clothes made for it, load them, put them on.
// For the player, or for somebody else.
class Change {
public:
    bool isBusy() const { return step_ != 0; }

    void begin(uint64_t model, uint32_t variant, const char* name, Handle other = {}) {
        end();
        other_ = other;
        name_ = name, model_ = model, variant_ = variant, since_ = nowMs(), step_ = 1;
        if (!native<bool>(Fact::ModelExists, model)) return fail("not in this version of the game");
        native(Fact::ModelAsk, model, false);
        hasModel_ = true;
    }
    void frame(const Now& n) {
        if (!step_) return;
        if (other_ && !exists(other_)) return end();
        if (nowMs() - since_ > 10000 || n.isDead) return fail("did not work");
        if (step_ == 1 && native<bool>(Fact::ModelLoaded, model_)) {
            outfit_ = routine<Outfit(uint64_t, uint32_t)>(Fact::OutfitFind)(model_, variant_);
            if (!outfit_.id) return fail("no clothes for this one");
            alignas(16) static uint8_t result[64];
            __builtin_memset(result, 0, sizeof result);
            routine<void(const Outfit*, int, void*, Zeros64)>(Fact::OutfitLoad)(&outfit_, 0, result, Zeros64{});
            hasOutfit_ = true, step_ = 2;
        } else if (step_ == 2 && native<bool>(Fact::OutfitLoaded, outfit_.id, static_cast<int>(outfit_.variant))) {
            native(Fact::Wear, other_ ? other_ : n.player, outfit_.id, static_cast<int>(outfit_.variant), false);
            if (!other_) wearing = model_, say(name_, "that is you now");
            end();
        }
    }
    void end() {
        if (hasOutfit_) routine<void(const Outfit*)>(Fact::OutfitFree)(&outfit_);
        if (hasModel_) native(Fact::ModelFree, model_, false);
        hasOutfit_ = hasModel_ = false, step_ = 0;
    }
    uint64_t wearing = 0; // 0: one's own

private:
    void fail(const char* why) { problem("P2", name_, why), end(); }
    const char* name_ = "";
    Handle other_ = {};
    uint64_t model_ = 0, since_ = 0;
    uint32_t variant_ = 0;
    int step_ = 0;
    Outfit outfit_ = {};
    bool hasModel_ = false, hasOutfit_ = false;
};
constinit Change change = {}, tailor = {};

// Living in the body of an animal. The own one waits, and must not get lost.
Handle ownBody, borrowed, leaving;
uint64_t switchedAt;

void becomeAnimal(Handle h, int) {
    if (!h) return; // the maker has told why
    const Now& n = powers::now();
    keep(h), keep(n.player);
    const Handle me = ownBody ? ownBody : n.player;
    if (!native<bool>(Fact::Become, 0, h, false, false, false)) return remove(h), problem("P3", "Animal", "the game does not let you be it");
    if (leaving) remove(leaving);
    leaving = borrowed; // everything else in this frame still thinks that it is the player
    ownBody = me, borrowed = h, switchedAt = n.ms;
    hold(ownBody, true);
    native(Fact::TasksStop, h, 0, 0, 1, 1, 0);
    say("Animal", "that is you now");
}

void backFromAnimal() {
    if (!ownBody) return;
    hold(ownBody, false);
    setPlace(ownBody, powers::now().place + Vec{0, 0, 0.6f});
    native(Fact::Become, 0, ownBody, false, false, false);
    if (leaving) remove(leaving);
    leaving = borrowed, switchedAt = nowMs();
    ownBody = borrowed = {};
}

// Which of the known clothes the game has for the one who is played now. A few are asked in each frame.
class Wardrobe {
public:
    void look(uint64_t model) {
        if (model != model_) model_ = model, next_ = count = 0, chosen = -1;
        constexpr int atOnce = 40;
        for (int i = 0; i < atOnce && next_ < size(tables::outfitRows) && count < size(found); i++, next_++) {
            const uint32_t key = tables::outfitRows[next_].key;
            const Outfit o = routine<Outfit(uint64_t, uint32_t)>(Fact::OutfitFind)(model, key);
            if (o.id && static_cast<uint32_t>(o.id) == key) found[count++] = static_cast<uint16_t>(next_);
        }
    }
    bool isDone() const { return next_ >= size(tables::outfitRows) || count >= size(found); }
    uint16_t found[600];
    int count = 0, chosen = -1;

private:
    uint64_t model_ = 0;
    int next_ = 0;
};
constinit Wardrobe wardrobe = {};
uint64_t wardrobeUntil, wearAt;

uint64_t myModel() {
    if (change.wearing) return change.wearing;
    const uint64_t model = powers::now().body.model();
    return model == jason || model == lucia ? model : lucia;
}

// The next clothes that fit somebody else. There is no list of them, so they are tried, a few in each frame.
struct Search {
    Handle who = {};
    uint64_t model = 0;
    int row = 0, by = 0, left = 0;
};
constinit Search search = {};
void lookForClothes() {
    constexpr int atOnce = 40, all = size(tables::outfitRows);
    for (int i = 0; i < atOnce && search.left > 0; i++, search.left--) {
        search.row = (search.row + search.by + all) % all;
        const auto& row = tables::outfitRows[search.row];
        const Outfit o = routine<Outfit(uint64_t, uint32_t)>(Fact::OutfitFind)(search.model, row.key);
        if (!o.id || static_cast<uint32_t>(o.id) != row.key) continue;
        tailor.begin(search.model, row.key, tables::pool + row.name, search.who);
        say("Clothes", tables::pool + row.name);
        cast::clothesFound(search.who, search.row);
        search.who = {};
        return;
    }
    if (!search.left) search.who = {}, say("Clothes", "no others for this one");
}

void arrivedPerson(Handle h, int as) {
    if (!h) return;
    cast::welcome(h, as == 1 ? cast::follows : as == 2 ? cast::guards : cast::walks);
}

bool isOn() { return change.isBusy() || tailor.isBusy() || search.who || ownBody || leaving || nowMs() < wardrobeUntil || wearAt; }

void frame(const Now& n) {
    change.frame(n), tailor.frame(n);
    if (search.who) exists(search.who) ? lookForClothes() : void(search.who = {});
    if (leaving && n.ms - switchedAt > 700) remove(leaving), leaving = {};
    if (ownBody && n.isDead) backFromAnimal();
    if (ownBody && !exists(ownBody)) ownBody = {};
    if (n.ms < wardrobeUntil) wardrobe.look(myModel());
    if (wearAt && n.ms > wearAt && !change.isBusy()) {
        wearAt = 0;
        if (wardrobe.chosen < 0 || wardrobe.chosen >= wardrobe.count) return; // it is somebody else by now, with other clothes
        const auto& o = tables::outfitRows[wardrobe.found[wardrobe.chosen]];
        change.begin(myModel(), o.key, tables::pool + o.name);
    }
}

bool stop() {
    change.end(), tailor.end(), search.who = {};
    wearAt = wardrobeUntil = 0;
    if (ownBody) backFromAnimal();
    if (leaving && nowMs() - switchedAt > 700) remove(leaving), leaving = {};
    return !leaving;
}

}

const Power castPower = {"People", isOn, frame, stop};

void cast::usePerson(int row) {
    const Now& n = powers::now();
    const tables::Entry& e = people.rows[row];
    const bool isAnimal = e.group == animals;
    if (asFriend == 0 && n.inMission) return say(people.name(row), "not during a mission");
    if (asFriend == 0 && !isAnimal) {
        if (n.car) return say(people.name(row), "get out of the vehicle first");
        if (ownBody) return say(people.name(row), "go back to yourself first");
        return change.begin(e.key, 0, people.name(row));
    }
    if (asFriend == 0 && (n.car || n.ms - switchedAt < 2000)) return say(people.name(row), n.car ? "get out of the vehicle first" : "a moment");
    Vec to = n.place + ahead(n.heading) * 3;
    float ground;
    to.z = surfaceBelow(to + Vec{0, 0, 2}, ground) ? ground : n.place.z - 1;
    const bool isGood = maker::add({.kind = Kind::Person, .model = e.key, .place = to, .heading = n.heading + pi, .tag = asFriend, .done = asFriend == 0 ? becomeAnimal : arrivedPerson});
    say(people.name(row), isGood ? "coming" : maker::lastProblem());
}

void cast::backToMyself() {
    if (ownBody) return backFromAnimal(), say("Yourself", "back again");
    // Who it is comes from the story, not from the body.
    const bool isJason = native<uint32_t>(Fact::CharacterNow, 0) == jasonName;
    change.begin(isJason ? jason : lucia, 0, isJason ? "Jason" : "Lucia");
    change.wearing = 0;
}

void cast::spinOutfit(int, int by) {
    wardrobeUntil = nowMs() + 20000;
    if (!wardrobe.count) return;
    wardrobe.chosen = (wardrobe.chosen + by + wardrobe.count) % wardrobe.count;
    wearAt = nowMs() + 450; // only the one where the player stops
}
void cast::tellOutfit(int, Text& out) {
    if (!wardrobe.count) return void(out << (nowMs() < wardrobeUntil ? "looking" : "change"));
    if (wardrobe.chosen < 0) return void(out << wardrobe.count << " there");
    out << tables::pool + tables::outfitRows[wardrobe.found[wardrobe.chosen]].name;
}

bool cast::dressSomebody(Handle who, uint64_t model, int by, int from) {
    if (search.who || tailor.isBusy()) return false;
    search.who = who, search.model = model, search.by = by, search.left = size(tables::outfitRows);
    search.row = from < 0 ? static_cast<int>(chance() * static_cast<float>(size(tables::outfitRows) - 1)) : from;
    return true;
}

constexpr Catalog people = {"Everybody", tables::peopleRows, size(tables::peopleRows), tables::peopleGroups, size(tables::peopleGroups), tables::peopleMakes, 0, Icon::Person, 2,
                            "Choose", cast::usePerson};

}
