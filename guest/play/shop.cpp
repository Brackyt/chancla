// The clothes shop: one piece after another, hair, beard, make-up and tattoos too. For the game they are all the same: pieces
// with a number, and a slot each goes into. What somebody wears is copied into a draft, changed there, loaded, and worn.
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "world.h"

namespace chancla {

int cast::shopCamera = 1, cast::keepsClothes;
constexpr const char* const cast::shopCameras[] = {"Off", "From the front", "From behind"};

namespace {

constexpr uint64_t jason = 0xfbf1dae41545b75d, lucia = 0x6b13b6b43f959856;
constexpr int pieceCount = size(tables::pieceRows), kindCount = size(tables::pieceGroups), mostWorn = 192;
constexpr uint32_t usualStyle = joaat("base");

const tables::Entry& entry(int row) { return tables::pieceRows[row]; }
uint32_t idOf(int row) { return static_cast<uint32_t>(entry(row).key); }
uint32_t slotOf(uint32_t id) { return native<uint32_t>(Fact::PieceSlot, id); }

// ---- slots that do not go together
constexpr uint32_t tshirts = joaat("tshirts"), tanktops = joaat("tanktops"), bras = joaat("bras"), bodice = joaat("bodice"), shirts = joaat("shirts"), sweatshirts = joaat("sweatshirts"), hoodies = joaat("hoodies"),
                   jackets = joaat("jackets"), pants = joaat("pants"), shorts = joaat("shorts"), skirts = joaat("skirts"), basebottoms = joaat("basebottoms"), dress = joaat("dress"), fullbody = joaat("fullbody"),
                   swimsuit = joaat("swimsuit"), costume = joaat("costume");
constexpr uint32_t tops[] = {tshirts, tanktops, bras, bodice, shirts, sweatshirts, hoodies}, bottoms[] = {pants, shorts, skirts, basebottoms}, inOnePiece[] = {dress, fullbody, swimsuit, costume},
                   notUnderJackets[] = {shirts, sweatshirts, hoodies}, headgear[] = {joaat("hats"), joaat("helmets")}, onFeet[] = {joaat("shoes"), joaat("boots")};
template <int n> bool isIn(const uint32_t (&list)[n], uint32_t slot) {
    for (const uint32_t s : list)
        if (s == slot) return true;
    return false;
}
// Whether what is in slot `worn` has to go when something comes into slot `comes`.
bool isRival(uint32_t worn, uint32_t comes) {
    if (!worn || !comes) return false;
    if (worn == comes) return true;
    if (comes == jackets && isIn(notUnderJackets, worn)) return true;
    if (worn == jackets && isIn(notUnderJackets, comes)) return true;
    if ((isIn(tops, comes) || isIn(bottoms, comes)) && isIn(inOnePiece, worn)) return true;
    if (isIn(inOnePiece, comes)) return isIn(inOnePiece, worn) || isIn(tops, worn) || isIn(bottoms, worn);
    return (isIn(headgear, comes) && isIn(headgear, worn)) || (isIn(onFeet, comes) && isIn(onFeet, worn));
}

// ---- which of the list this version of the game knows. Asked once, some in each frame
uint8_t isUnknown[pieceCount / 8 + 1];
int asked, missing;
void askSome() {
    constexpr int atOnce = 90;
    for (int i = 0; i < atOnce && asked < pieceCount; i++, asked++)
        if (!slotOf(idOf(asked))) isUnknown[asked / 8] = static_cast<uint8_t>(isUnknown[asked / 8] | 1 << asked % 8), missing++;
    if (asked == pieceCount) report("clothes: pieces that this game does not know ", "", missing);
}
// The list says for whom: 1 both, 2 men, 3 women. Anybody but the two may try everything.
bool fits(int row) {
    const uint64_t model = powers::now().body ? powers::now().body.model() : 0;
    const int whom = entry(row).make;
    return whom == 1 || (model != jason && model != lucia) || whom == (model == jason ? 2 : 3);
}
bool isShown(int row) { return fits(row) && !(isUnknown[row / 8] >> row % 8 & 1); }

// ---- what somebody wears right now
struct Dress {
    uint64_t piece[mostWorn]; // number, and style above it
    int count = 0;
};
void readWorn(Thing body, Dress& out) {
    constexpr uint32_t inGroup = 3, stepOf = 0x28;
    out.count = 0;
    const uint64_t look = body && known(Fact::PersonLook) ? routine<uint64_t(uint32_t)>(Fact::PersonLook)(body.id()) : 0;
    if (!isPointer(look)) return;
    const uint32_t count = at<uint32_t>(look + 0x160);
    for (uint32_t i = 0; i < count && i < mostWorn; i++) {
        const uint64_t group = at<uint64_t>(look + 0x168 + 8ull * (i / inGroup));
        const uint64_t choice = isPointer(group) ? at<uint64_t>(group + i % inGroup * stepOf + 8) : 0;
        if (isPointer(choice)) out.piece[out.count++] = at<uint64_t>(choice);
    }
}
constinit Dress worn = {}, first = {};
uint64_t firstModel, wornAt;
const Dress& wornNow() {
    if (const uint64_t ms = nowMs(); ms > wornAt) wornAt = ms + 400, readWorn(powers::now().body, worn);
    return worn;
}
bool wears(const Dress& d, uint32_t id) {
    for (int i = 0; i < d.count; i++)
        if (static_cast<uint32_t>(d.piece[i]) == id) return true;
    return false;
}

struct Zeros64 { uint64_t v[8]; };
struct Outfit { uint64_t id; uint32_t variant; };

// Some pieces are only there as long as the outfit they came with is loaded. So the first one stays loaded.
constinit Outfit own = {};
void holdOwn(Thing body) {
    const uint64_t look = routine<uint64_t(uint32_t)>(Fact::PersonLook)(body.id());
    const uint64_t list = isPointer(look) && at<uint32_t>(look + 0x154) ? at<uint64_t>(look + 0x158) : 0, one = isPointer(list) ? at<uint64_t>(list) : 0;
    if (!isPointer(one)) return;
    own = {at<uint64_t>(one + 0x178), at<uint32_t>(one + 0x180)};
    if (!own.id) return;
    alignas(16) static uint8_t result[64];
    __builtin_memset(result, 0, sizeof result);
    routine<void(const Outfit*, int, void*, Zeros64)>(Fact::OutfitLoad)(&own, 0, result, Zeros64{});
}
void dropOwn() {
    if (own.id) routine<void(const Outfit*)>(Fact::OutfitFree)(&own);
    own = {}, first.count = 0, firstModel = 0;
}

void noteMine(uint32_t id);
// What is said, and noted as the player's own choice, once it is really on.
struct News {
    const char *what = nullptr, *how = "";
    uint32_t id = 0;
};

// One change at a time: what goes and what comes, or a whole set of pieces.
class Fitting {
public:
    bool isBusy() const { return draft_ != none; }

    // `goes`: whether the piece in this slot has to go
    template <class Goes> bool change(const uint32_t* comes, int count, Goes goes, const News& news = {}) {
        if (!open()) return false;
        news_ = news;
        if (!native<bool>(Fact::DraftCopy, powers::now().player, draft_)) return fail("the game does not copy what you wear");
        static Dress now;
        read(now);
        if (!now.count) return fail("nothing was copied");
        for (int i = 0; i < now.count; i++) {
            const auto id = static_cast<uint32_t>(now.piece[i]);
            if (goes(id, slotOf(id))) native<bool>(Fact::DraftRemove, draft_, id);
        }
        for (int i = 0; i < count; i++)
            if (!native<bool>(Fact::DraftAdd, draft_, comes[i] | static_cast<uint64_t>(usualStyle) << 32)) return fail("the game does not take this piece");
        return load();
    }
    bool wearAll(const uint64_t* piece, int count, const News& news) {
        if (!open()) return false;
        news_ = news;
        int taken = 0;
        for (int i = 0; i < count; i++) taken += native<bool>(Fact::DraftAdd, draft_, piece[i]);
        if (taken * 2 < count) return fail("the game does not know these pieces any more");
        return load();
    }
    void frame(const Now& n) {
        if (!isBusy()) return;
        if (!exists(who_) || who_ != n.player) return end();
        if (native<bool>(Fact::OutfitLoaded, outfit_.id, static_cast<int>(outfit_.variant))) {
            if (!native<bool>(Fact::Wear, who_, outfit_.id, static_cast<int>(outfit_.variant), false)) return void(fail("the game does not put it on"));
            end(), wornAt = n.ms + 300;
            if (news_.id) noteMine(news_.id);
            if (news_.what) say(news_.what, news_.how);
        } else if (n.ms - since_ > 10000) {
            fail("it did not load");
        }
    }
    void end() {
        if (isBusy()) native(Fact::DraftFree, draft_);
        draft_ = none;
    }

private:
    static constexpr uint32_t none = 0xffffffff;
    static constexpr uint64_t draftSize = 0x80;

    uint64_t place() const { return live(Fact::Drafts) + (draft_ & 0xffff) * draftSize; }
    bool open() {
        if (isBusy()) return false;
        const uint32_t d = native<uint32_t>(Fact::DraftNew);
        if ((d & 0xffff) >= 192) return problem("P4", "Clothes", "the game has no room for a draft"), false;
        draft_ = d, who_ = powers::now().player, since_ = nowMs();
        return true;
    }
    bool fail(const char* why) { return problem("P4", "Clothes", why), end(), false; }
    void read(Dress& out) const {
        const uint32_t count = at<uint32_t>(place() + 0x4c);
        const uint64_t list = at<uint64_t>(place() + 0x50);
        out.count = 0;
        for (uint32_t i = 0; isPointer(list) && i < count && i < mostWorn; i++) out.piece[out.count++] = at<uint64_t>(list + 8ull * i);
    }
    bool load() {
        constexpr int how = 6;
        {
            const Calling calling(Fact::DraftLoad);
            if (!routine<bool(uint32_t, int, Zeros64)>(Fact::DraftLoad)(draft_, how, Zeros64{})) return fail("the game does not load it");
        }
        outfit_ = {at<uint64_t>(place()), at<uint32_t>(place() + 8)};
        return outfit_.id ? true : fail("it has no number");
    }

    uint32_t draft_ = none;
    Handle who_;
    uint64_t since_ = 0;
    Outfit outfit_ = {};
    News news_ = {};
};
constinit Fitting fitting = {};

// ---- what the player chose here, so that it can be put on again after the story changed the clothes
uint32_t mine[32];
int mineCount;
uint64_t mineModel, lookAgainAt;
void noteMine(uint32_t id) {
    const uint32_t slot = slotOf(id);
    for (int i = 0; i < mineCount; i++)
        if (isRival(slotOf(mine[i]), slot)) mine[i--] = mine[--mineCount];
    if (mineCount < size(mine)) mine[mineCount++] = id;
}
void forgetMine(uint32_t id) {
    for (int i = 0; i < mineCount; i++)
        if (mine[i] == id) mine[i--] = mine[--mineCount];
}

// ---- the row where the player stands: kind, piece, colour
int kind = 11, chosen = -1; // 11: T-shirts and tops
int wanted = -1, takesOff = -1;
uint32_t takesOne; // only this piece of that kind. 0: all of them
Handle firstBody;
uint64_t wantedAt;

bool canDress(const char* what) {
    const Now& n = powers::now();
    // Others can lose their head when they are put together anew.
    if (n.body.model() != jason && n.body.model() != lucia) return say(what, "only as Jason or Lucia"), false;
    if (n.car) return say(what, "get out of the vehicle first"), false;
    if (n.isDead || n.inScene) return say(what, "not right now"), false;
    if (firstModel && firstModel != n.body.model()) dropOwn(), mineCount = 0;
    // Another body of the same person, or the story changed everything: "Undo" has to lead back to what they wear now.
    if (firstModel && !cast::keepsClothes) {
        readWorn(n.body, worn);
        bool isOurs = !mineCount;
        for (int i = 0; i < mineCount; i++) isOurs = isOurs || wears(worn, mine[i]);
        if (firstBody != n.player || !isOurs) dropOwn(), mineCount = 0;
    }
    if (!firstModel) {
        readWorn(n.body, first);
        if (!first.count) return problem("P4", "Clothes", "what you wear cannot be read"), false;
        firstModel = n.body.model(), firstBody = n.player, holdOwn(n.body);
    }
    mineModel = firstModel;
    return true;
}
void film(int group) {
    const Now& n = powers::now();
    if (!cast::shopCamera || n.car || n.velocity.flat() > 1) return;
    float up = 0, far = 2.6f;
    if (group <= 10 || group == 31 || group == 32) up = 0.6f, far = 1.05f; // the head
    else if (group <= 16) up = 0.2f, far = 1.8f;
    else if (group <= 21) up = -0.4f, far = 1.9f;
    else if (group == 22) up = -0.8f, far = 1.5f;
    const Vec middle = n.place + Vec{0, 0, up}, way = ahead(n.heading + (cast::shopCamera == 2 ? pi : 0.0f));
    Vec eye = middle + way * far + Vec{0, 0, 0.1f}, hit;
    if (lineHits(middle, eye, 1, n.player, hit)) eye = middle + (hit - middle) * 0.85f;
    world::watch(n.player, eye, 5000, up);
}
void wear(int row, uint32_t delay) {
    chosen = row, kind = entry(row).group, wanted = row, takesOff = -1, takesOne = 0, wantedAt = nowMs() + delay;
    film(kind);
}
void now() {
    if (takesOff >= 0) {
        const int group = takesOff;
        const uint32_t one = takesOne;
        takesOff = -1, takesOne = 0;
        if (!canDress("Clothes")) return;
        const uint32_t slot = chosen >= 0 && entry(chosen).group == group ? slotOf(idOf(chosen)) : 0;
        const auto goes = [&](uint32_t id, uint32_t s) {
            if (one) return id == one;
            const int row = garments.find(id);
            return (row >= 0 && entry(row).group == group) || (slot && s == slot && row >= 0);
        };
        const char* const name = one ? garments.name(chosen) : tables::pool + tables::pieceGroups[group];
        readWorn(powers::now().body, worn);
        int gone = 0;
        for (int i = 0; i < worn.count; i++)
            if (const auto id = static_cast<uint32_t>(worn.piece[i]); goes(id, slotOf(id))) gone++, forgetMine(id);
        if (!gone) return say(name, "you wear none from the list");
        fitting.change(nullptr, 0, goes, {name, "off"});
        return;
    }
    const int row = wanted;
    wanted = -1;
    if (row < 0 || !canDress(garments.name(row))) return;
    const uint32_t id = idOf(row), slot = slotOf(id);
    if (!slot) return say(garments.name(row), "not in this version of the game");
    fitting.change(&id, 1, [&](uint32_t, uint32_t s) { return isRival(s, slot); }, {garments.name(row), *garments.second(row) ? garments.second(row) : "on you", id});
}
void putOnAgain(const Now& n) {
    if (n.ms < lookAgainAt) return;
    lookAgainAt = n.ms + 3000;
    if (!mineCount || n.inMission || n.inScene || n.isDead || n.car || n.body.model() != mineModel || wanted >= 0 || takesOff >= 0) return;
    const Dress& d = wornNow();
    if (!d.count) return;
    static uint32_t lost[size(mine)];
    int count = 0;
    for (int i = 0; i < mineCount; i++)
        if (!wears(d, mine[i])) lost[count++] = mine[i];
    if (!count) return;
    lookAgainAt = n.ms + 15000; // should the game not want it, do not ask all the time
    fitting.change(lost, count, [&](uint32_t, uint32_t s) {
        for (int i = 0; i < count; i++)
            if (isRival(s, slotOf(lost[i]))) return true;
        return false;
    });
}

bool isOn() { return fitting.isBusy() || wanted >= 0 || takesOff >= 0 || (asked > 0 && asked < pieceCount) || (cast::keepsClothes && mineCount) || own.id || firstModel; }
void frame(const Now& n) {
    if (asked > 0 && asked < pieceCount) askSome();
    fitting.frame(n);
    if ((wanted >= 0 || takesOff >= 0) && n.ms >= wantedAt && !fitting.isBusy()) now();
    if (cast::keepsClothes && !fitting.isBusy()) putOnAgain(n);
}
void wakeUp() {
    if (!asked) askSome();
}

// The next garment by name, or the next colour of this one.
int next(int from, int by, bool isColour) {
    const int group = kind;
    int begin = 0, end = 0;
    for (int i = 0; i < pieceCount; i++)
        if (entry(i).group == group) begin = end ? begin : i, end = i + 1;
    if (!end) return -1;
    const int all = end - begin;
    int row = from >= begin && from < end ? from : by > 0 ? end - 1 : begin;
    const uint32_t name = from >= begin && from < end ? entry(from).name : 0;
    for (int k = 0; k < all; k++) {
        row = begin + (row - begin + by + all) % all;
        if (!isShown(row)) continue;
        if (isColour ? entry(row).name == name : entry(row).name != name) break;
        if (k == all - 1) return -1;
    }
    if (isColour || by > 0) return isShown(row) ? row : -1;
    // Backwards one lands on the last colour. The first one is nicer.
    for (int k = row - 1; k >= begin && entry(k).name == entry(row).name; k--)
        if (isShown(k)) row = k;
    return isShown(row) ? row : -1;
}
void tellPosition(Text& out, bool isColour) {
    int count = 0, mineIs = 0;
    uint32_t last = 0;
    for (int i = 0; i < pieceCount; i++) {
        if (entry(i).group != kind || !isShown(i)) continue;
        if (isColour ? entry(i).name != entry(chosen).name : entry(i).name == last) continue;
        last = entry(i).name, count++;
        if (isColour ? i == chosen : entry(i).name == entry(chosen).name) mineIs = count;
    }
    out << ", " << mineIs << " of " << count;
}

void useGarment(int row) {
    wakeUp();
    if (wears(wornNow(), idOf(row))) return chosen = row, kind = entry(row).group, wanted = -1, takesOff = kind, takesOne = idOf(row), wantedAt = 0, film(kind); // once more takes it off
    wear(row, 0);
}

// What is shown under "What I wear".
struct Spot { uint8_t kinds[4]; };
constexpr Spot spots[] = {{{0, 1, 0xff, 0xff}}, {{2, 0xff, 0xff, 0xff}}, {{3, 0xff, 0xff, 0xff}}, {{5, 0xff, 0xff, 0xff}}, {{7, 0xff, 0xff, 0xff}}, {{11, 12, 13, 14}}, {{15, 0xff, 0xff, 0xff}}, {{17, 18, 19, 20}}, {{22, 0xff, 0xff, 0xff}}, {{34, 0xff, 0xff, 0xff}}};
int rowIn(int spot, int* many = nullptr) {
    const Dress& d = wornNow();
    static int cached[size(spots)], counts[size(spots)];
    static uint64_t cachedAt;
    if (cachedAt != wornAt) {
        cachedAt = wornAt;
        for (int s = 0; s < size(spots); s++) cached[s] = -1, counts[s] = 0;
        for (int i = 0; i < d.count; i++) {
            const int row = garments.find(static_cast<uint32_t>(d.piece[i]));
            if (row < 0) continue;
            for (int s = 0; s < size(spots); s++)
                for (const uint8_t k : spots[s].kinds)
                    if (k == entry(row).group) cached[s] = row, counts[s]++;
        }
    }
    if (many) *many = counts[spot];
    return cached[spot];
}

}

const Power shopPower = {"Clothes", isOn, frame, [] {
                             wanted = takesOff = -1, cast::keepsClothes = 0;
                             fitting.end(), dropOwn(); // what is worn stays
                             return true;
                         }};

void cast::forgetPieces() { mineCount = 0, wanted = takesOff = -1; }

void cast::spinKind(int, int by) {
    wakeUp();
    for (int i = 0; i < kindCount; i++) {
        kind = (kind + by + kindCount) % kindCount;
        bool isThere = false;
        for (int r = 0; r < pieceCount && !isThere; r++) isThere = entry(r).group == kind && isShown(r);
        if (isThere) break;
    }
    chosen = -1, film(kind);
    const Dress& d = wornNow();
    for (int i = 0; i < d.count; i++)
        if (const int row = garments.find(static_cast<uint32_t>(d.piece[i])); row >= 0 && entry(row).group == kind) chosen = row;
}
void cast::tellKind(int, Text& out) { out << tr(tables::pool + tables::pieceGroups[kind]); }
void cast::spinGarment(int, int by) {
    wakeUp();
    const int row = next(chosen, by, false);
    if (row >= 0) wear(row, 400); // only the one where the player stops
}
void cast::tellGarment(int, Text& out) {
    if (chosen < 0) return void(out << tr("try one"));
    out << garments.name(chosen), tellPosition(out, false);
}
void cast::spinColour(int, int by) {
    wakeUp();
    if (chosen < 0) return say("Colour", "choose a piece first");
    const int row = next(chosen, by, true);
    row < 0 || row == chosen ? say("Colour", "there is only this one") : wear(row, 400);
}
void cast::tellColour(int, Text& out) {
    if (chosen < 0) return void(out << "-");
    out << (*garments.second(chosen) ? garments.second(chosen) : tr("the only one")), tellPosition(out, true);
}
void cast::takeOffKind() { wakeUp(), wanted = -1, takesOff = kind, wantedAt = 0, film(kind); }
void cast::takeOffSpot(int spot) {
    const int row = rowIn(spot);
    if (row < 0) return say("Clothes", "nothing there from the list");
    chosen = row, kind = entry(row).group, wanted = -1, takesOff = kind, wantedAt = 0, film(kind);
}
void cast::tellSpot(int spot, Text& out) {
    int many;
    const int row = rowIn(spot, &many);
    if (row < 0) return void(out << "-");
    out << garments.name(row);
    if (many > 1) out << " +" << many - 1;
}
bool cast::wearVest() {
    constexpr const char* what = "Armour";
    if (fitting.isBusy() || wanted >= 0 || takesOff >= 0) return say(what, "one moment"), false;
    if (!canDress(what)) return false;
    const int row = garments.find(powers::now().body.model() == jason ? 0x63eebfa8 : 0xaa9decef); // "Body Armor". The chest guards beside it in the list have no plates
    int vest = -1;
    for (int i = 0; row >= 0 && i < pieceCount; i++) {
        if (entry(i).name != entry(row).name || !fits(i) || !slotOf(idOf(i))) continue;
        if (wears(wornNow(), idOf(i))) return say(what, "this vest has no plates"), false;
        if (vest < 0) vest = i;
    }
    if (vest < 0) return say(what, "this version of the game has no vest for you"), false;
    wanted = vest, takesOne = 0, wantedAt = 0;
    return true;
}
void cast::asBefore() {
    if (!first.count || firstModel != powers::now().body.model()) return say("Clothes", "nothing was changed yet");
    if (fitting.isBusy()) return say("Clothes", "one moment");
    if (fitting.wearAll(first.piece, first.count, {"Clothes", "as before"})) mineCount = 0, chosen = -1, wanted = takesOff = -1, film(26);
}
void cast::keepDress(int slot) {
    const uint64_t model = powers::now().body.model();
    SavedDress& s = saved().dress[slot];
    uint64_t whose;
    uint32_t outfit;
    // Only the two are kept piece by piece. As somebody else, the whole outfit is.
    if (wholeOutfit(whose, outfit) && ((model != jason && model != lucia) || (whose != jason && whose != lucia))) {
        const Saving saving;
        s = {}, s.model = whose, s.outfit = outfit;
        return say("My look", "kept");
    }
    if (model != jason && model != lucia) return say("My look", "put something on here first");
    static Dress d;
    readWorn(powers::now().body, d);
    if (!d.count) return say("My look", "what you wear cannot be read");
    if (d.count > SavedDress::most) return say("My look", "too many pieces");
    const Saving saving;
    s = {};
    s.model = model, s.count = static_cast<uint32_t>(d.count);
    for (int i = 0; i < d.count; i++) s.piece[i] = d.piece[i];
    say("My look", "kept");
}
void cast::useDress(int slot) {
    const SavedDress& s = saved().dress[slot];
    if (!s.model) return keepDress(slot);
    if (!s.count) return wearWhole(s.model, s.outfit);
    if (s.model != powers::now().body.model()) return say("My look", s.model == jason ? "made for Jason" : "made for Lucia");
    if (fitting.isBusy()) return say("My look", "one moment");
    if (!canDress("My look")) return;
    if (fitting.wearAll(s.piece, static_cast<int>(least(s.count, static_cast<uint32_t>(SavedDress::most))), {"My look", "on you"})) mineCount = 0, film(26);
}
void cast::tellDress(int slot, Text& out) {
    const SavedDress& s = saved().dress[slot];
    if (!s.model) return void(out << "Free");
    if (!s.count) return void(out << nameOfWhole(s.model, s.outfit));
    out << (s.model == jason ? "Jason" : "Lucia") << ", " << static_cast<int>(s.count) << " pieces";
}
// The outfits that builds until 15 kept in a place of their own.
void cast::takeOverLooks() {
    for (SavedLook& l : saved().look) {
        if (!l.model) continue;
        for (SavedDress& s : saved().dress) {
            if (s.model) continue;
            const Saving saving;
            s = {}, s.model = l.model, s.outfit = l.outfit, l = {};
            break;
        }
    }
}

constexpr Catalog garments = {"All pieces", tables::pieceRows, size(tables::pieceRows), tables::pieceGroups, size(tables::pieceGroups), tables::pieceMakes, 0, Icon::Shirt, 6, "Put on, or off", useGarment, isShown};

}
