#include "world.h"

#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <sys/mman.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "fact_signs.h"
#include "rooms.h"
#include "fact_tables.h"

namespace sim {

namespace {
// Variations of vehicles: one company is whole by itself, one goes onto the clean taxi, one only onto the plain vehicle.
struct Variation { uint32_t id; uint64_t model; bool isWhole; };
const Variation* variationOf(uint32_t id) {
    static constexpr Variation all[] = {
        {0x9df1da5c, 0xbf0a70c52349c98f, true}, {0xf090d78e, 0xbf0a70c52349c98f, true}, {0x6d44b3a6, 0xbf0a70c52349c98f, true},
        {0x27d61769, 0xafb9906d03f76a66, false}, {0x3277d47d, 0xafb9906d03f76a66, true},
        {0xa04b9dd2, 0xbcaf15c845737bdd, false}, {0x9a557cd4, 0xbcaf15c845737bdd, false}, {0xfa671efe, 0xbcaf15c845737bdd, true}};
    for (const Variation& v : all)
        if (v.id == id && world().knowsVariations) return &v;
    return nullptr;
}

constexpr uint64_t scriptResult = 0x5c217, renderResult = 0x7e4de7;
constexpr int playersPerFrame = 4;
constexpr uint64_t library = 0x880000000; // where a system function is
constexpr uint32_t sound = 0x1ffff;

World& w() { return world(); }
void broken(const std::string& what) { if (w().broken.size() < 20) w().broken.push_back(what); }
template <class T> void put(uint8_t* at, size_t place, T value) { std::memcpy(at + place, &value, sizeof value); }
template <class T> T get(const uint8_t* at, size_t place) { T v; std::memcpy(&v, at + place, sizeof v); return v; }

struct Item { uint64_t a, b, c; uint32_t type, zero; uint64_t data, d; };
struct Call { uint64_t *in, *out; int32_t count; };

uint8_t *items[5], *flags;
uint32_t tags[5][3200];
uint8_t lists[5][0x40];
Shape shapes[5][3200];
uint16_t turnOf[5][3200];
uint64_t scriptPointers[16];
alignas(16) uint8_t scriptBodies[3][0x400];
uint8_t thingQueue[0x40], handleTable[0x40];
std::vector<uint64_t> modelKeys;
std::vector<uint32_t> modelPlaces;
bool isUndead(uint64_t model) { return model == 0xfbc06c02c6060292 || model == 0x45ab7e764ce674a0 || model == 0xcf33e8150110e5c8; }
uint32_t keyboardState = 99;

float f(uint64_t cell) { float v; std::memcpy(&v, &cell, 4); return v; }
uint64_t bits(float v) { uint32_t b; std::memcpy(&b, &v, 4); return b; }
Handle handleAt(const Call* c, int i) { return {c->in[i], c->in[i + 1]}; }
V vectorAt(const Call* c, int i) { V v; std::memcpy(&v, c->in + i, 16); return v; }
void answer(Call* c, V v) { std::memcpy(c->out, &v, 16); }
void answer(Call* c, Handle h) { c->out[0] = h.low, c->out[1] = h.high; }
void answer(Call* c, float v) { c->out[0] = bits(v); }
void answer(Call* c, bool v) { c->out[0] = 0xabcdef00 | v; } // only the low byte counts
void answer(Call* c, int v) { c->out[0] = 0x7700000000000000 | static_cast<uint32_t>(v); }

bool isInSea(V v) { return v.x > World::seaFrom; }
float floorAt(V v) { return isInSea(v) ? -30 : World::ground; }

// Each handler gets its arguments after they were compared with what the native takes.
using Handler = std::function<void(Call*)>;
#define E(i) w().extras[handleAt(c, i)]

uint32_t runningScript();
void gunBegin(Call* c);
void gunAdd(Call* c);
void gunCommit(Call* c);
void gunUse(Call* c);
std::map<Fact, Handler> makeHandlers() {
    std::map<Fact, Handler> h;
    h[Fact::FrameCount] = [](Call* c) { answer(c, w().frameCount); };
    h[Fact::EntityExists] = [](Call* c) { answer(c, w().memory(handleAt(c, 0)) != nullptr); };
    h[Fact::SetInvincible] = [](Call* c) { E(0).isInvincible = c->in[2]; };
    h[Fact::GetProofs] = [](Call* c) { answer(c, E(0).proofs); };
    h[Fact::SetProofs] = [](Call* c) { E(0).proofs = static_cast<int>(c->in[2]); };
    h[Fact::DamageScale] = [](Call* c) { E(0).scale[static_cast<int>(c->in[2])] = f(c->in[3]); };
    h[Fact::WantedLevel] = [](Call* c) { answer(c, w().stars); };
    h[Fact::WantedMost] = [](Call* c) { answer(c, w().starsAllowed); };
    h[Fact::WantedLimit] = [](Call* c) { w().starsAllowed = static_cast<int>(c->in[0]); if (w().starsAllowed < 0 || w().starsAllowed > 6) broken("stars: no such limit"); if (w().starsAllowed == 6 && w().scoreMost < 17011) broken("six stars: the score comes first"); };
    h[Fact::ScoreMost] = [](Call* c) { w().scoreMost = static_cast<int>(c->in[0]); };
    h[Fact::WantedOff] = [](Call* c) { w().starsOff = c->in[2]; };
    h[Fact::WantedIsOff] = [](Call* c) { answer(c, w().starsForbidden || w().starsOff); };
    h[Fact::LawActive] = [](Call* c) { answer(c, w().stars > 0 || w().searchGoesOn); };
    h[Fact::PoliceSaw] = [](Call*) { w().policeKnow = 60; };
    h[Fact::WantedClear] = [](Call*) {
        const int done = w().crimesForgotten + (w().crimesForgotten && w().chaseEnded);
        if (w().starsNeed <= done) w().stars = 0, w().searchGoesOn = false;
    };
    h[Fact::CrimesForget] = [](Call*) { w().crimesForgotten = true; };
    h[Fact::ChaseEnd] = [](Call*) { w().chaseEnded = true; };
    h[Fact::PoliceClear] = [](Call*) { w().policeCleared = true; };
    h[Fact::WantedSet] = [](Call* c) {
        const int to = static_cast<int>(c->in[2]);
        if (to == 0 && w().policeCleared && w().starsNeed <= 3) w().stars = 0;
        if (to > w().stars && !w().starsForbidden && !w().starsOff) w().stars = std::min({to, w().starsAllowed, w().scoreMost > 17010 ? 6 : 5});
    };
    h[Fact::BodyIsOnline] = [](Call* c) { answer(c, w().isOnline || w().isOnlineAlways ? 1 : 0); };
    h[Fact::ScriptIsOnline] = [](Call* c) { answer(c, w().isOnline ? 1 : 0); };
    h[Fact::Health] = [](Call* c) { answer(c, E(0).health); };
    h[Fact::SetHealth] = [](Call* c) { E(0).health = static_cast<int>(c->in[2]); };
    h[Fact::MostHealth] = [](Call* c) { answer(c, 200); };
    h[Fact::IsDead] = [](Call* c) { answer(c, E(0).isDead); };
    h[Fact::Place] = [](Call* c) { answer(c, w().place(handleAt(c, 0))); };
    h[Fact::SetPlace] = [](Call* c) {
        if (const Handle in = E(0).car; in.low) // a passenger is out of the vehicle then
            for (Handle& g : w().extras[in].guests) if (g == handleAt(c, 0)) g = {}, E(0).car = {};
        w().setPlace(handleAt(c, 0), vectorAt(c, 2));
    };
    h[Fact::Rotation] = [](Call* c) { answer(c, E(0).angles); };
    h[Fact::SetRotation] = [](Call* c) { w().setAngles(handleAt(c, 0), vectorAt(c, 2)), E(0).velocity = {}; };
    h[Fact::Heading] = [](Call* c) { answer(c, E(0).angles.z); };
    h[Fact::SetHeading] = [](Call* c) { V a = E(0).angles; a.z = f(c->in[2]), w().setAngles(handleAt(c, 0), a); };
    h[Fact::Velocity] = [](Call* c) {
        if (E(0).driver.low && !(E(0).driver == w().player) && E(0).pace > 0) return answer(c, E(0).driven);
        const Extra& e = E(0);
        const V at = w().place(handleAt(c, 0));
        const float dx = e.goal.x - at.x, dy = e.goal.y - at.y, far = std::sqrt(dx * dx + dy * dy);
        if (e.pace > 0 && far > 0.3f && !e.car.low) return answer(c, V{dx / far * e.pace * 1.6f, dy / far * e.pace * 1.6f, 0});
        answer(c, e.velocity);
    };
    h[Fact::SetVelocity] = [](Call* c) {
        const V v = vectorAt(c, 2);
        if (!(std::abs(v.x) < 400 && std::abs(v.y) < 400 && std::abs(v.z) < 400)) broken("a speed that cannot be");
        // Somebody on their feet or in a jump is moved by the animation, not by a speed.
        const Handle who = handleAt(c, 0);
        if (w().memory(who)[0x30] == 3 && !E(0).hasFallen && (E(0).jumpLeft > 0 || w().place(who).z < floorAt(w().place(who)) + 1.05f)) return;
        if (w().frameCount < E(0).freeFrom) return;
        E(0).velocity = v, w().pushed.insert(who);
    };
    // Kind 12 is the push that only knocks people over.
    h[Fact::Explode] = [](Call* c) {
        const V at = vectorAt(c, 0);
        for (const Handle p : w().all(3)) {
            const V o = w().place(p);
            if (c->in[2] == 12 && !(p == w().player) && std::hypot(o.x - at.x, o.y - at.y, o.z - at.z) < 2) w().extra(p).hasFallen = true;
        }
    };
    h[Fact::GoLimp] = [](Call* c) {
        const auto* p = reinterpret_cast<const int32_t*>(c->in[2]);
        if (w().memory(handleAt(c, 0))[0x30] != 3 || static_cast<uint32_t>(p[0]) != 0x4349e22b || p[1] < 500 || p[2] < p[1]) broken("go limp: wrong numbers");
        if (w().limpWorks) E(0).hasFallen = true;
        answer(c, true);
    };
    h[Fact::IsFalling] = [](Call* c) { answer(c, E(0).hasFallen); };
    h[Fact::Burn] = [](Call* c) { E(0).isBurning = f(c->in[2]) > 0; };
    h[Fact::CarExplode] = [](Call* c) { E(0).isDead = true; };
    h[Fact::Spin] = [](Call* c) { answer(c, E(0).spin); };
    h[Fact::SetSpin] = [](Call* c) { if (w().frameCount >= E(0).freeFrom) E(0).spin = vectorAt(c, 2); };
    h[Fact::Freeze] = [](Call* c) {
        Extra& e = E(0);
        if (w().memory(handleAt(c, 0))[0x30] == 3) { // a person is held for a script, and only that one can let go
            if (c->in[2]) e.holders.insert(runningScript());
            else e.holders.erase(runningScript());
            e.isFrozen = !e.holders.empty();
            return;
        }
        if (E(0).isFrozen && !c->in[2]) E(0).freeFrom = w().frameCount + w().freesAfter;
        e.isFrozen = c->in[2];
    };
    h[Fact::CamShake] = [](Call*) { w().isShaking = true; };
    h[Fact::CamShaking] = [](Call* c) { answer(c, w().isShaking); };
    h[Fact::CamShakeEnd] = [](Call*) { w().isShaking = false; };
    h[Fact::FocusAmount] = [](Call* c) { answer(c, w().focus[c->in[2] & 1]); };
    h[Fact::FocusActive] = [](Call* c) { answer(c, false); };
    h[Fact::FocusEnabled] = [](Call* c) { answer(c, true); };
    h[Fact::FocusMeter] = [](Call* c) { w().focus[c->in[2] & 1] = w().focusMost[c->in[2] & 1] * f(c->in[3]); };
    h[Fact::FitnessRules] = [](Call* c) {
        static int rules[4][4] = {{0, 0, 100, 0}, {0, 0, 200, 96}, {0, 0, 300, 72}, {0, 0, 0, 48}};
        const bool isThere = (c->in[0] == 0x072b3ff4 || c->in[0] == 0xd058819f) && c->in[2] < 4;
        *reinterpret_cast<uint8_t*>(c->in[3]) = isThere;
        answer(c, 0), c->out[0] = isThere ? reinterpret_cast<uint64_t>(rules[c->in[2]]) : 0;
    };
    h[Fact::CharacterId] = [](Call* c) { answer(c, c->in[0] == 0x072b3ff4 ? 71 : c->in[0] == 0xd058819f ? 72 : 0); };
    h[Fact::CharacterRank] = [](Call* c) { answer(c, w().ranks[{static_cast<int>(c->in[0]), static_cast<int>(c->in[1])}]); };
    h[Fact::CharacterRankSet] = [](Call* c) { w().ranks[{static_cast<int>(c->in[0]), static_cast<int>(c->in[1])}] = static_cast<int>(c->in[2]); };
    h[Fact::BodyRank] = [](Call* c) { answer(c, w().bodyRanks[static_cast<int>(c->in[2])]); };
    h[Fact::BodyRankSet] = [](Call* c) {
        const int which = static_cast<int>(c->in[2]);
        w().bodyRanks[which] = static_cast<int>(c->in[3]);
        if (which == 33) w().focusMost[0] = 0.8f * static_cast<float>(w().bodyRanks[which]);
    };
    h[Fact::SwitchStart] = [](Call* c) {
        const auto* p = reinterpret_cast<const uint8_t*>(c->in[0]);
        V from, to;
        std::memcpy(&from, p, 16), std::memcpy(&to, p + 16, 16);
        if (std::memcmp(&from, &to, 16) || get<uint64_t>(p, 0x20) != w().modelOf(w().player) || get<uint64_t>(p, 0x38)) broken("switch: not in place");
        w().switching = 90, w().switched++;
    };
    h[Fact::SwitchGoes] = [](Call* c) { answer(c, w().switching > 0 && w().switching-- > 0); };
    h[Fact::SwitchStage] = [](Call* c) { answer(c, w().switching > 40 ? 3 : 7); };
    h[Fact::SwitchStop] = [](Call*) {
        if (w().switching > 41) broken("switch: stopped too early");
        w().switching = 0;
    };
    h[Fact::NitroThere] = [](Call* c) { answer(c, w().hasNitro.contains(handleAt(c, 0)) || w().nitroRoom[handleAt(c, 0)] > 0 || (w().nitroFits && E(0).parts.contains(0x587b20f4))); };
    h[Fact::NitroFill] = [](Call* c) { w().nitroLevel[handleAt(c, 0)] = f(c->in[2]); };
    h[Fact::NitroRoom] = [](Call* c) { w().nitroRoom[handleAt(c, 0)] = f(c->in[2]); };
    h[Fact::MapUncover] = [](Call* c) { if (c->in[2] != 0x36548962) broken("map: another one"); w().uncovered++; };
    h[Fact::MapRedraw] = [](Call*) { w().redrawn++; };
    // A simple eye: what is ahead of it, as wide as it is far.
    h[Fact::ScreenPlace] = [](Call* c) {
        const V p = vectorAt(c, 0), ahead = w().var<V>(Fact::CameraAhead), eye = w().eye;
        const float x = p.x - eye.x, y = p.y - eye.y, flat = std::hypot(ahead.x, ahead.y), along = (x * ahead.x + y * ahead.y) / flat, side = (x * ahead.y - y * ahead.x) / flat;
        float* const to[] = {reinterpret_cast<float*>(c->in[2]), reinterpret_cast<float*>(c->in[3])};
        *to[0] = along > 0 ? 0.5f + side / along * 0.5f : 1, *to[1] = along > 0 ? 0.5f - (p.z - eye.z) / along * 0.9f : 1;
        answer(c, along > 0 && std::abs(*to[0] - 0.5f) < 0.5f ? 0 : 2);
    };
    h[Fact::FocusEndless] = [](Call* c) { w().isFocusEndless[c->in[2] & 1] = c->in[3]; };
    h[Fact::Collision] = [](Call* c) { E(0).hasCollision = c->in[2]; };
    h[Fact::Visible] = [](Call* c) { E(0).isVisible = c->in[2]; };
    h[Fact::Alpha] = [](Call* c) { E(0).alpha = static_cast<int>(c->in[2]); };
    h[Fact::AlphaEnd] = [](Call* c) { E(0).alpha = 255; };
    h[Fact::PassThrough] = [](Call* c) { w().passes.insert({handleAt(c, 0), handleAt(c, 2)}); };
    h[Fact::PassEnd] = [](Call* c) { std::erase_if(w().passes, [&](const auto& p) { return p.first == handleAt(c, 0) || p.second == handleAt(c, 0); }); };
    h[Fact::CollisionIsOff] = [](Call* c) { answer(c, !E(0).hasCollision); };
    h[Fact::IsAttached] = [](Call* c) { answer(c, static_cast<bool>(E(0).attachedTo.low)); };
    h[Fact::Flee] = [](Call* c) {
        Extra& e = E(0);
        if (!(e.isFleeing = w().fleeingWorks)) return;
        const V at = w().place(handleAt(c, 0)), from = w().place(handleAt(c, 2));
        if (e.car.low) w().extra(e.car).velocity = {0, 12, 0};
        else e.goal = {at.x + 10 * (at.x - from.x), at.y + 10 * (at.y - from.y), at.z}, e.pace = 3;
    };
    h[Fact::IsFleeing] = [](Call* c) { answer(c, E(0).isFleeing); };
    h[Fact::TasksStop] = [](Call* c) { if (E(0).car.low && !(handleAt(c, 0) == w().player)) w().extras[E(0).car].pace = 0; E(0).isFleeing = false, E(0).pace = 0, E(0).fights = {}, E(0).follows = {}, E(0).entering = {}, E(0).pullsOut = false, E(0).climbs = 0; };
    h[Fact::CalmPerson] = [](Call* c) { E(0).isCalm = c->in[2]; };
    h[Fact::Attach] = [](Call* c) { Extra& e = E(0); e.isSolidWhenAttached = c->in[11]; e.attachedTo = handleAt(c, 2), e.bone = static_cast<int>(c->in[4]), e.offset = vectorAt(c, 5), e.turned = vectorAt(c, 7); };
    h[Fact::Detach] = [](Call* c) { E(0).attachedTo = {}; };
    h[Fact::KeepEntity] = [](Call* c) { E(0).isKept = true; };
    h[Fact::Wake] = [](Call* c) { E(0).isAwake = true; };
    h[Fact::HeightAbove] = [](Call* c) { const V p = w().place(handleAt(c, 0)); answer(c, p.z - floorAt(p)); };
    h[Fact::ModelExists] = [](Call* c) { answer(c, !w().noModel.contains(c->in[0])); };
    h[Fact::ModelAsk] = [](Call* c) {
        w().askedModels[c->in[0]]++;
        if (std::ranges::find(modelKeys, c->in[0]) == modelKeys.end()) modelKeys.push_back(c->in[0]), modelPlaces.push_back(static_cast<uint32_t>(modelKeys.size()) + 7);
        uint8_t* const bucket = reinterpret_cast<uint8_t*>(World::real(w().live(Fact::ModelPlaces))) + 4;
        put(bucket, 4, static_cast<uint32_t>(modelKeys.size())), put(bucket, 8, modelKeys.data()), put(bucket, 0x18, modelPlaces.data());
    };
    h[Fact::ModelLoaded] = [](Call* c) {
        static std::map<uint64_t, int> looks;
        answer(c, w().askedModels[c->in[0]] > 0 && ++looks[c->in[0]] % 4 == 0);
    };
    h[Fact::ModelFree] = [](Call* c) { if (--w().askedModels[c->in[0]] < 0) broken("a model was let go too often"); };
    h[Fact::OutfitLoaded] = [](Call* c) { answer(c, w().askedOutfits[c->in[0]] > 0); };
    h[Fact::Wear] = [](Call* c) {
        if (!w().askedOutfits[c->in[2]]) broken("wear: not loaded");
        for (const auto& d : w().drafts) if (d.isTaken && d.id && d.id == c->in[2]) E(0).wears = d.pieces;
        answer(c, true);
    };
    // Drafts, as they lie in the game: number at 0, count at 0x4c, pieces at 0x50.
    static const auto draftAt = [](uint64_t d) -> World::Draft* {
        const auto i = d & 0xffff;
        if (i >= w().drafts.size() || !w().drafts[i].isTaken) return broken("draft: not taken"), nullptr;
        return &w().drafts[i];
    };
    static const auto showDraft = [](uint64_t i) {
        uint8_t* const p = &w().var<uint8_t>(Fact::Drafts) + (i & 0xffff) * 0x80;
        auto& d = w().drafts[i & 0xffff];
        put(p, 0, d.id), put(p, 8, 7u), put(p, 0x4c, static_cast<uint32_t>(d.pieces.size())), put(p, 0x50, d.pieces.data());
    };
    h[Fact::DraftNew] = [](Call* c) {
        for (uint32_t i = 5; i < w().drafts.size(); i++) if (!w().drafts[i].isTaken) return w().drafts[i] = World::Draft{true, {}, 0}, showDraft(i), answer(c, static_cast<int>(i | 0x30000));
        answer(c, 0xffff);
    };
    h[Fact::DraftCopy] = [](Call* c) { if (auto* d = draftAt(c->in[2])) d->pieces = E(0).wears, showDraft(c->in[2]); answer(c, true); };
    h[Fact::DraftAdd] = [](Call* c) {
        const bool isKnown = World::slotOfPiece(static_cast<uint32_t>(c->in[1])) != 0;
        if ((c->in[1] >> 32) != 0x44e21c90) broken("draft: an unusual style");
        if (auto* d = draftAt(c->in[0]); d && isKnown) d->pieces.push_back(c->in[1]), showDraft(c->in[0]);
        answer(c, isKnown);
    };
    h[Fact::DraftRemove] = [](Call* c) {
        if (auto* d = draftAt(c->in[0])) std::erase_if(d->pieces, [&](uint64_t p) { return static_cast<uint32_t>(p) == static_cast<uint32_t>(c->in[1]); }), showDraft(c->in[0]);
        answer(c, true);
    };
    h[Fact::DraftFree] = [](Call* c) { if (auto* d = draftAt(c->in[0])) { if (d->id) w().askedOutfits[d->id]--; *d = {}; } };
    h[Fact::PieceSlot] = [](Call* c) { answer(c, static_cast<int>(World::slotOfPiece(static_cast<uint32_t>(c->in[0])))); };
    h[Fact::Become] = [](Call* c) {
        w().player = handleAt(c, 1);
        answer(c, true);
    };
    h[Fact::WeaponHas] = [](Call* c) { answer(c, E(0).flags[static_cast<int>(c->in[2]) | 0x40000000]); };
    h[Fact::Ray] = [](Call* c) { w().last[Fact::RayResult] = {c->in[2], c->in[3]}; V from = vectorAt(c, 0), to = vectorAt(c, 2); std::memcpy(w().last[Fact::RayResult].data(), &to, 16); w().last[Fact::Ray] = {bits(from.z), c->in[4], bits(from.x), bits(from.y), c->in[5]}; answer(c, 7); };
    h[Fact::RayResult] = [](Call* c) {
        V to;
        std::memcpy(&to, w().last[Fact::RayResult].data(), 16);
        const float from = f(w().last[Fact::Ray][0]);
        float height;
        Handle ramp;
        if (w().rampAt(to, height, ramp) && from > height && to.z < height) {
            to.z = height, *reinterpret_cast<int*>(c->in[1]) = 1, *reinterpret_cast<V*>(c->in[2]) = to, *reinterpret_cast<Handle*>(c->in[4]) = ramp;
            return answer(c, 2);
        }
        const float fromY = f(w().last[Fact::Ray][3]);
        if (fromY < w().wallAt && to.y >= w().wallAt && from < w().wallTop) {
            to.y = w().wallAt, *reinterpret_cast<int*>(c->in[1]) = 1, *reinterpret_cast<V*>(c->in[2]) = to;
            return answer(c, 2);
        }
        // Somebody or something in the way, for those who look for that.
        if (w().last[Fact::Ray][1] == 0x1f) {
            const V a = {f(w().last[Fact::Ray][2]), f(w().last[Fact::Ray][3]), from};
            const V d = {to.x - a.x, to.y - a.y, to.z - a.z};
            const float all = d.x * d.x + d.y * d.y + d.z * d.z;
            float first = 1;
            for (int k = 2; k < 4; k++)
                for (const Handle h : w().all(k)) {
                    if (h.low == w().last[Fact::Ray][4]) continue;
                    const V p = w().place(h);
                    const float part = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y + (p.z - a.z) * d.z) / all, 0.0f, 1.0f);
                    if (part >= first || std::hypot(a.x + d.x * part - p.x, a.y + d.y * part - p.y, a.z + d.z * part - p.z) > (k == 2 ? 1.2f : 0.5f)) continue;
                    first = part, *reinterpret_cast<int*>(c->in[1]) = 1, *reinterpret_cast<V*>(c->in[2]) = p, *reinterpret_cast<Handle*>(c->in[4]) = h;
                }
            if (first < 1) return answer(c, 2);
        }
        const bool hits = to.z < World::ground - 0.01f && from > World::ground;
        *reinterpret_cast<int*>(c->in[1]) = hits;
        if (hits) {
            const float fromX = f(w().last[Fact::Ray][2]), part = (from - World::ground) / (from - to.z);
            to = {fromX + (to.x - fromX) * part, fromY + (to.y - fromY) * part, World::ground}, *reinterpret_cast<V*>(c->in[2]) = to;
        }
        answer(c, 2);
    };
    h[Fact::CameraPlace] = [](Call* c) { V p = w().place(w().player); p.y -= 4, p.z += 2, answer(c, p); };
    h[Fact::PersonFlag] = [](Call* c) { E(0).flags[static_cast<int>(c->in[2])] = c->in[3]; };
    h[Fact::PlateMost] = [](Call* c) { // the plates come with the vest
        const bool hasVest = std::ranges::any_of(E(0).wears, [](uint64_t p) { return w().vestHasPlates && World::slotOfPiece(static_cast<uint32_t>(p)) == World::slotOfPiece(0x63eebfa8); });
        answer(c, hasVest ? 25.0f : 0.0f);
    };
    h[Fact::IsJumping] = [](Call* c) { answer(c, w().tellsJumps && E(0).jumpLeft > 0); };
    h[Fact::IsShooting] = [](Call* c) { answer(c, E(0).flags[-2]); };
    h[Fact::GoTo] = [](Call* c) { E(0).follows = {}; if (w().walkingWorks) E(0).goal = vectorAt(c, 2), E(0).pace = f(c->in[4]); };
    h[Fact::Crew] = [](Call* c) { answer(c, Handle{0, 5}); };
    h[Fact::CrewJoin] = [](Call* c) { E(0).crew = handleAt(c, 2); };
    h[Fact::CrewLeave] = [](Call* c) { E(0).crew = {}; };
    h[Fact::ClipLoaded] = [](Call* c) { answer(c, w().calls[Fact::ClipAsk] > 3); };
    h[Fact::ClipPlay] = [](Call* c) {
        E(0).clips++;
        const auto* p = reinterpret_cast<const uint8_t*>(c->in[2]);
        const bool isStrike = get<uint32_t>(p, 8) == 0x1bf6ff90; // once, and one that is in the set
        const uint32_t clip = get<uint32_t>(p, 0xc);
        if (isStrike ? get<int32_t>(p, 0x28) < 500 || get<uint64_t>(p, 0x38) || clip < 0x500 || clip > 0x502 : get<int32_t>(p, 0x28) != -1 || get<uint64_t>(p, 0x38) != 1) broken("clip: how long?");
        if (get<float>(p, 0x14) != 1 || !get<uint32_t>(p, 8)) broken("clip: wrong numbers");
    };
    h[Fact::SeatIn] = [](Call* c) {
        const int seat = static_cast<int>(c->in[4]);
        if (seat < 0) {
            if (seat != -1) broken("seat");
            return w().sit(handleAt(c, 0), handleAt(c, 2));
        }
        if (seat > 2 || E(2).guests[static_cast<size_t>(seat)].low) return broken("a seat that is not free");
        E(2).guests[static_cast<size_t>(seat)] = handleAt(c, 0), E(0).car = handleAt(c, 2);
    };
    h[Fact::CarEnter] = [](Call* c) { if (E(0).car.low) broken("gets in twice"); 
        // From the other side, or to a seat behind without a door, they go through the seat of somebody else.
        const V at = w().place(handleAt(c, 0)), to = w().place(handleAt(c, 2));
        const float* right = reinterpret_cast<const float*>(w().memory(handleAt(c, 2)) + 0x40);
        const bool isLeft = (at.x - to.x) * right[0] + (at.y - to.y) * right[1] < 0;
        E(0).entering = handleAt(c, 2), E(0).seat = static_cast<size_t>(c->in[5]);
        E(0).pullsOut = w().alwaysPullsOut || isLeft != (E(0).seat == 1) || (E(0).seat && !w().hasBackDoors);
        w().pulledOut += E(0).pullsOut;
    };
    h[Fact::CarDoorClear] = [](Call* c) { answer(c, c->in[4] == 0 || w().hasBackDoors); };
    h[Fact::IsPullingOut] = [](Call* c) { answer(c, E(0).pullsOut); };
    h[Fact::CarLeave] = [](Call* c) {
        for (Handle& g : w().extras[E(0).car].guests) if (g == handleAt(c, 0)) g = {};
        E(0).car = {};
    };
    h[Fact::CarSeats] = [](Call* c) { answer(c, 4); };
    h[Fact::CarSeatFree] = [](Call* c) {
        const auto seat = static_cast<int>(c->in[2]);
        bool isFree = seat >= 0 && seat < 3 && !E(0).guests[static_cast<size_t>(seat)].low;
        for (const auto& [h, e] : w().extras) isFree = isFree && !(e.climbs > 0 && e.entering == handleAt(c, 0) && e.seat == static_cast<size_t>(seat));
        answer(c, isFree);
    };
    h[Fact::InCombat] = [](Call* c) { answer(c, E(0).fights == handleAt(c, 2)); };
    h[Fact::InMelee] = [](Call* c) {
        const V a = w().place(handleAt(c, 0)), b = E(0).fights.low ? w().place(E(0).fights) : V{1e9f, 0, 0};
        answer(c, w().meleeWorks && std::hypot(a.x - b.x, a.y - b.y) < 9);
    };
    h[Fact::Attack] = [](Call* c) {
        if (handleAt(c, 0) == handleAt(c, 2) || (handleAt(c, 2) == w().player && !w().mayAttackMe)) broken("attacks the wrong one");
        E(0).follows = {}, E(0).pace = 0;
        if (w().combatWorks) E(0).fights = handleAt(c, 2);
    };
    h[Fact::ForceDeath] = [](Call* c) { E(0).isDead = true; };
    h[Fact::Bullet] = [](Call* c) {
        const V to = vectorAt(c, 2);
        for (const Handle p : w().all(3)) if (const V o = w().place(p); std::hypot(o.x - to.x, o.y - to.y, o.z - to.z) < 1) w().extra(p).health -= static_cast<int>(c->in[4]);
    };
    h[Fact::DriveTo] = [](Call* c) {
        const Handle car = handleAt(c, 2);
        if (!(w().extra(car).driver == handleAt(c, 0))) return broken("somebody drives who is not at the wheel");
        E(2).goal = vectorAt(c, 4), E(2).pace = f(c->in[6]), E(2).follows = {};
    };
    h[Fact::DriveEscort] = [](Call* c) { if (w().followingWorks) E(2).follows = handleAt(c, 4), E(2).pace = f(c->in[7]), E(2).offset = {0, -f(c->in[9]), 0}; };
    h[Fact::DriveAuto] = [](Call* c) {
        const int mode = static_cast<int>(c->in[2]);
        if (const uint8_t* car = w().memory(handleAt(c, 0)); !car || car[0x30] != 2) return broken("the autopilot wants a vehicle");
        if (mode < 0 || mode > 6) return;
        E(0).isAuto = w().autopilotWorks, E(0).autoMode = mode;
        if (mode == 4 && w().autopilotWorks) w().flee(static_cast<int>(c->in[6]), f(c->in[5]));
    };
    h[Fact::DoorOf] = [](Call* c) {
        for (const auto& [key, g] : w().gates) if (g.thing == handleAt(c, 0)) return void(c->out[0] = key);
        c->out[0] = w().modelOf(handleAt(c, 0)) == 0x88f8e77793317ce0 ? 0xd00d0000d00d : 0;
    };
    h[Fact::DoorClosed] = [](Call* c) { const auto g = w().gates.find(c->in[0]); answer(c, g == w().gates.end() ? !w().isVaultOpen : !g->second.isOpen); };
    h[Fact::DoorLock] = [](Call* c) { if (!w().gates.contains(c->in[0]) && (c->in[4] & 1)) w().vaultLocks[c->in[1] ? 8 : 7] = 0; };
    h[Fact::DoorOpen] = [](Call* c) {
        if (const auto g = w().gates.find(c->in[0]); g != w().gates.end()) return void(g->second.isOpen = g->second.isOpen || (!g->second.isLocked && f(c->in[1]) * static_cast<float>(g->second.side) > 0));
        if (c->in[0] != 0xd00d0000d00d) return broken("opens a door that is none");
        bool isLocked = false;
        for (const uint8_t l : w().vaultLocks) isLocked = isLocked || l;
        if (!isLocked && f(c->in[1]) < 0) w().isVaultOpen = true;
    };
    h[Fact::LimitsOff] = [](Call* c) {
        w().limitsOff = static_cast<uint32_t>(c->in[0]) != 0;
        if (w().version.rows[static_cast<int>(Fact::LimitsAreOff)].address) w().var<uint8_t>(Fact::LimitsAreOff) = w().limitsOff;
    };
    h[Fact::LimitHere] = [](Call* c) {
        const int which = static_cast<int>(c->in[1]);
        if (which < 0 || which >= 96) return broken("asks for a limit that does not exist");
        answer(c, !(c->in[0] & 0xff) && (w().stubborn.contains(which) || (w().limits.contains(which) && !w().limitsOff)));
    };
    h[Fact::DriveAutoIs] = [](Call* c) { answer(c, E(0).isAuto); };
    h[Fact::DriveEnd] = [](Call* c) { E(0).isAuto = false, w().fleeing = 0; };
    h[Fact::DriveChase] = [](Call* c) {
        const Handle car = E(0).car, whom = E(2).car;
        if (!car.low || !(w().extra(car).driver == handleAt(c, 0))) return broken("chases without a vehicle");
        if (car == whom) return broken("chases itself");
        if (w().chaseWorks && whom.low) w().extra(car).follows = whom, w().extra(car).pace = 60, w().extra(car).offset = {0, -8, 0};
    };
    h[Fact::ChaseRoom] = [](Call* c) { if (const Handle car = E(0).car; car.low) w().extra(car).offset = {0, -f(c->in[2]), 0}; };
    h[Fact::DriveSpeed] = [](Call* c) { if (E(0).car.low && w().extra(E(0).car).pace > 0) w().extra(E(0).car).pace = std::max(0.01f, f(c->in[2])); };
    h[Fact::SideAdd] = [](Call* c) { *reinterpret_cast<uint32_t*>(c->in[1]) = static_cast<uint32_t>(c->in[0]); answer(c, true); };
    h[Fact::SideFeel] = [](Call* c) { if (c->in[0] > 5) broken("feels more than hate"); };
    h[Fact::GoToThing] = [](Call* c) { E(0).fights = {}, E(0).follows = handleAt(c, 2), E(0).offset = {}, E(0).nearEnough = f(c->in[5]), E(0).pace = f(c->in[6]) < 0.1f ? 0 : f(c->in[6]); };
    h[Fact::Hurt] = [](Call* c) { E(0).health -= static_cast<int>(c->in[2]); };
    // Bones with up on their x and ahead on their y, which the game says nowhere. One it does not know is the middle of the body.
    struct Bone { uint32_t name; int index; float side, up; };
    static constexpr Bone bones[] = {{0x34c53e77, 40, 0, 0.62f}, {0xfa0cc6e4, 12, 0, 0.3f}, {0x8133de19, 1, 0, 0.02f}, {0xb35aba83, 60, 0.3f, -0.1f}, {0xa49bbd43, 61, -0.3f, -0.1f}, {0xb409b89d, 58, 0.3f, 0.15f}, {0x052ea8fa, 59, -0.3f, 0.15f}};
    static const auto boneOf = [](uint64_t name) { const auto b = std::ranges::find(bones, static_cast<uint32_t>(name), &Bone::name); return b == std::end(bones) ? nullptr : b; };
    h[Fact::BonePlace] = [](Call* c) {
        V p = w().place(handleAt(c, 0));
        const Bone* const b = boneOf(c->in[2]);
        const V off = vectorAt(c, 3), a = E(0).angles;
        const float s = std::sin(a.z), k = std::cos(a.z);
        if (b) p.z += b->up, p.x += k * b->side, p.y += s * b->side;
        p.z += off.x, p.x += -s * off.y - k * off.z, p.y += k * off.y - s * off.z, answer(c, p);
    };
    h[Fact::BoneIndex] = [](Call* c) { const Bone* const b = boneOf(c->in[2]); answer(c, b ? b->index : -1); };
    h[Fact::DamagedBy] = [](Call* c) { answer(c, handleAt(c, 0) == w().player && w().hurtBy.low && handleAt(c, 2) == w().hurtBy); };
    h[Fact::DamageForget] = [](Call*) { w().hurtBy = {}; };
    h[Fact::Drunk] = [](Call* c) { E(0).isDrunk = c->in[2]; };
    h[Fact::BlipEntity] = [](Call* c) { w().blips.insert(++w().blipLast); answer(c, w().blipLast); };
    h[Fact::BlipAt] = [](Call* c) { w().blips.insert(++w().blipLast); answer(c, w().blipLast); };
    // The map keeps its mark for good, and hides it when there is no waypoint.
    static uint8_t mapMark[0x200];
    h[Fact::WaypointSet] = [](Call* c) {
        const float at[2] = {f(c->in[0]), f(c->in[1])};
        std::memcpy(mapMark + 0xd0, at, 8), mapMark[0x14a] = 0, w().var<uint8_t*>(Fact::Waypoint) = mapMark, w().waypoint = V{at[0], at[1], f(c->in[2])};
    };
    h[Fact::WaypointOff] = [](Call*) { if (uint8_t* mark = w().var<uint8_t*>(Fact::Waypoint)) mark[0x14a] = 1; w().waypoint = {}; };
    h[Fact::PersonFree] = [](Call* c) {
        const Handle h = *reinterpret_cast<Handle*>(c->in[0]);
        if (!w().memory(h) || !w().extra(h).isKept) return broken("somebody is let go who was not kept");
        w().extra(h).isKept = false, w().letGo.insert(h);
    };
    h[Fact::BlipExists] = [](Call* c) { answer(c, w().blips.contains(static_cast<int>(c->in[0]))); };
    h[Fact::BlipRemove] = [](Call* c) { if (!w().blips.erase(*reinterpret_cast<int*>(c->in[0]))) broken("a mark that is not there"); };
    // Roads: a net of streets, one every 50 m.
    h[Fact::RoadNear] = [](Call* c) {
        V v = vectorAt(c, 0);
        v.x = std::round(v.x / 50) * 50, v.z = World::ground;
        const bool isLand = !isInSea(v);
        if (isLand) *reinterpret_cast<V*>(c->in[2]) = v, *reinterpret_cast<float*>(c->in[3]) = 0;
        answer(c, isLand);
    };
    h[Fact::Follow] = [](Call* c) { E(0).follows = handleAt(c, 2), E(0).offset = vectorAt(c, 4), E(0).pace = w().followingWorks ? f(c->in[6]) : 0; };
    h[Fact::StandStill] = [](Call* c) { E(0).pace = 0; };
    h[Fact::Side] = [](Call* c) { answer(c, 0x6f0783f5); };
    h[Fact::SideSet] = [](Call* c) { E(0).side = static_cast<uint32_t>(c->in[2]); };
    h[Fact::Resurrect] = [](Call* c) { if (!E(0).isDead) broken("woken up without being dead"); E(0).isDead = false; };
    h[Fact::WeaponEquipB] = [](Call* c) { E(0).inHand = static_cast<uint32_t>(c->in[2]); };
    h[Fact::WeaponHeld] = [](Call* c) { *reinterpret_cast<uint32_t*>(c->in[2]) = E(0).inHand; answer(c, true); };
    h[Fact::GunBegin] = gunBegin, h[Fact::GunAdd] = gunAdd, h[Fact::GunCommit] = gunCommit, h[Fact::GunUse] = gunUse;
    h[Fact::CarOf] = [](Call* c) { answer(c, E(0).car); };
    h[Fact::CarSeat] = [](Call* c) { answer(c, static_cast<int>(c->in[2]) == -1 ? E(0).driver : Handle()); };
    h[Fact::CarEngine] = [](Call* c) { E(0).engine = static_cast<int>(c->in[2]); };
    h[Fact::VariationFits] = [](Call* c) { const Variation* v = variationOf(static_cast<uint32_t>(c->in[1])); answer(c, v && v->model == c->in[0]); };
    h[Fact::VariationWhole] = [](Call* c) { const Variation* v = variationOf(static_cast<uint32_t>(c->in[0])); answer(c, v && v->isWhole); };
    h[Fact::CarPartOn] = [](Call* c) { E(0).parts.insert(static_cast<uint32_t>(c->in[2])); };
    h[Fact::CarPartOff] = [](Call* c) { E(0).parts.erase(static_cast<uint32_t>(c->in[2])); };
    h[Fact::Surface] = [](Call* c) {
        const V p = vectorAt(c, 0);
        const float floor = isInSea(p) ? World::sea : World::ground;
        if (p.z < floor) return answer(c, 0);
        *reinterpret_cast<float*>(c->in[3]) = floor;
        answer(c, isInSea(p) ? 1 : 2);
    };
    h[Fact::WaterHeight] = [](Call* c) {
        const V p = vectorAt(c, 0);
        if (isInSea(p)) *reinterpret_cast<float*>(c->in[2]) = World::sea;
        answer(c, isInSea(p));
    };
    h[Fact::ClockSet] = [](Call* c) { if (c->in[0] > 23) broken("clock: 24"); std::array<int, 3> t = {static_cast<int>(c->in[0]), static_cast<int>(c->in[1]), 0}; std::memcpy(&w().var<int>(Fact::Clock), t.data(), 12); };
    h[Fact::GameSpeed] = [](Call* c) { w().gameSpeed = f(c->in[0]); if (w().gameSpeed < 0.05f || w().gameSpeed > 1) broken("game speed that locks the game"); };
    h[Fact::FrameSeconds] = [](Call* c) { answer(c, 0.016f * w().gameSpeed); };
    h[Fact::InMetric] = [](Call* c) { answer(c, w().isMetric ? 1 : 0); };
    h[Fact::CamMake] = [](Call* c) { answer(c, 31); };
    h[Fact::CamPlayerShown] = [](Call* c) { answer(c, true); };
    h[Fact::InScene] = [](Call* c) { answer(c, w().isInScene); };
    h[Fact::FxLoaded] = [](Call* c) { answer(c, w().calls[Fact::FxLoad] > 0); };
    h[Fact::CharacterNow] = [](Call* c) { answer(c, static_cast<int>(w().character)); };
    h[Fact::ProfileOfNow] = [](Call* c) { answer(c, static_cast<int>(w().character == 0x072b3ff4 ? World::jasonRecord : w().character == 0xd058819f ? World::luciaRecord : 0)); };
    const auto profile = [](Call* c) { const auto p = w().profiles.find(static_cast<uint32_t>(c->in[0])); return p == w().profiles.end() ? nullptr : &p->second; };
    h[Fact::ProfileSet] = [profile](Call* c) { if (auto* p = profile(c)) p->number = f(c->in[1]); };
    h[Fact::ProfileNumber] = [profile](Call* c) { const auto* p = profile(c); answer(c, p ? p->number : 0.0f); };
    h[Fact::ProfileLevel] = [profile](Call* c) { const auto* p = profile(c); answer(c, !p ? 6 : p->number <= -130 ? 2 : p->number <= -61 ? 4 : p->number <= -20 ? 5 : 7); };
    h[Fact::ProfileDeed] = [](Call* c) { w().doDeed(static_cast<uint32_t>(c->in[0]), static_cast<uint32_t>(c->in[1])); };
    h[Fact::ProfileStage] = [profile](Call* c) { const auto* p = profile(c); answer(c, p ? p->stage : 0); };
    h[Fact::ProfileToStage] = [profile](Call* c) { if (auto* p = profile(c)) p->stage = static_cast<int>(c->in[1]); };
    h[Fact::PictureLoaded] = [](Call* c) { answer(c, w().askedPictures[c->in[0]] > 0); };
    h[Fact::Sprite] = [](Call* c) {
        const uint32_t which = w().var<uint32_t>(Fact::FrameFlip) & 1;
        uint8_t* const list = &w().var<uint8_t>(Fact::Sprites) + which * 0x7d08;
        const uint32_t n = get<uint32_t>(list, 0x7d00);
        if (!w().askedPictures[c->in[0]]) broken("picture: not loaded");
        std::memcpy(list + n * 0x50, c->in, 0x50);
        put(list, 0x7d00, n + 1);
        w().spritesShown++;
        w().spritePlaces.push_back({f(c->in[2]), f(c->in[3]), f(c->in[4]), f(c->in[5])});
    };
    return h;
}
const std::map<Fact, Handler>& handlers() {
    static const std::map<Fact, Handler> all = makeHandlers();
    return all;
}

// Things that only work while a script of the game is at work.
const std::set<Fact> needScript = {Fact::CamMake, Fact::ModelAsk, Fact::CarExplode, Fact::CrewJoin, Fact::CrewLeave, Fact::KeepEntity};
uint32_t runningScript() {
    const uint64_t stand = *w().threadSlot;
    return !stand ? w().running : get<uint32_t>(reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(stand), 8)), 0x350);
}

std::string checkArguments(const char* sign, const Call* c) {
    int i = 0;
    for (; *sign && *sign != '>' && *sign != '-'; sign++) {
        const uint64_t cell = i < c->count ? c->in[i] : ~0ull;
        if (i >= c->count) return "too few arguments";
        switch (*sign) {
        case 'h': {
            const Handle h = handleAt(c, i);
            if (h.low && !w().memory(h)) return "somebody who is not there any more";
            i += 2;
            break;
        }
        case 'v': {
            const V v = vectorAt(c, i);
            if (!(std::abs(v.x) < 1e5f && std::abs(v.y) < 1e5f && std::abs(v.z) < 1e5f)) return "a place that cannot be";
            i += 2;
            break;
        }
        case 'f': if (cell >> 32 || !std::isfinite(f(cell))) return "argument " + std::to_string(i) + " is no number"; i++; break;
        case 'b': if (cell > 1) return "argument " + std::to_string(i) + " is no yes or no"; i++; break;
        case 'i': if (static_cast<int64_t>(cell) > 0xffffffffll || static_cast<int64_t>(cell) < -0x80000000ll) return "argument " + std::to_string(i) + " is too large"; i++; break;
        case 'p': if (cell < w().guestStart || cell >= w().guestEnd || cell % 4) return "argument " + std::to_string(i) + " is no address of ours"; i++; break;
        case 'k': if (!(cell >> 32)) return "argument " + std::to_string(i) + " is no 64-bit name"; i++; break;
        default: return "unknown sign";
        }
    }
    return i == c->count ? "" : "too many arguments: " + std::to_string(c->count);
}

void dispatch(Call* c, uint32_t which) {
    const auto fact = static_cast<Fact>(which);
    if (std::any_of(c->out, c->out + 4, [](uint64_t v) { return v != 0; })) broken("the result was not empty");
    // Only this one may be asked about somebody who is gone.
    if (fact == Fact::EntityExists) return w().calls[fact]++, handlers().at(fact)(c);
    if (const std::string wrong = checkArguments(chancla::factSigns[which], c); !wrong.empty()) return broken(std::string(chancla::factNames[which]) + ": " + wrong);
    if (needScript.contains(fact) && !runningScript()) broken(std::string(chancla::factNames[which]) + ": no script is at work");
    w().calls[fact]++;
    if (fact != Fact::Ray && fact != Fact::RayResult) w().last[fact].assign(c->in, c->in + c->count);
    if (const auto h = handlers().find(fact); h != handlers().end()) h->second(c);
}

// The player's native is real machine code here, as the call inside it is what brings us our frames.
int locks;
void playerHandle(Call* c) {
    if (locks < 1) broken("the lock was not taken");
    locks--;
    if (w().isPlaying) answer(c, w().player);
}
uint64_t lockTake(uint64_t lock) {
    if (lock != w().live(Fact::GameLock) && lock != World::real(w().live(Fact::GameLock))) broken("another lock");
    locks++;
    return w().originalLocks++, 1;
}
void lockDrop(uint64_t) { locks--; }

// ---- inner routines
void scriptNumber(uint32_t* out) { *out = runningScript(); }
void thingHandle(uint8_t* thing, Handle* out, int) {
    const int kind = thing[0x30];
    *out = {0x10000ull * static_cast<uint64_t>(kind) + get<uint32_t>(thing, 0x9c) + 0x100000000ull, 1};
}
uint8_t* handleThing(const Handle* h) { return w().memory(*h); }
int32_t carMake(const uint8_t* r, const uint8_t* callbacks, int32_t* status) {
    static int busy;
    if (get<int32_t>(r, 0x1c) != -1 || r[0x3a] != 1 || r[0x45] != 1 || get<float>(r, 0x54) != 3 || reinterpret_cast<uint64_t>(r) % 32) broken("car: wrong request");
    for (int i = 0; i < 0x60; i++) if (callbacks[i]) broken("car: callbacks");
    if (++busy % 3 == 0) return *status = 1, -1;
    if (w().count(2) > World::slotsEach[2] - 6) return *status = 0, -1;
    uint64_t model = get<uint64_t>(r, 0);
    std::array<uint32_t, 3> looks = {};
    if (r[0x47]) {
        const Variation* v = variationOf(static_cast<uint32_t>(model));
        if (!v || !v->isWhole || model >> 32 || get<uint32_t>(r, 0x5c) > 1) return broken("car: no such variation"), *status = 2, -1;
        model = v->model, looks = {v->id, get<uint32_t>(r, 0x18), get<uint32_t>(r, 0x5c) ? *get<const uint32_t*>(r, 0x60) : 0};
    }
    w().pending.push_back({w().frameCount + 3, 2, model, get<V>(r, 0x20), get<float>(r, 0x30), {}, looks});
    w().pending.back().at.w = 0;
    return *status = 5, 0x7fff0001; // a number that fits nothing: the menu has to look for it
}
void removeThing(uint8_t* thing) {
    Handle h;
    thingHandle(thing, &h, 0);
    if (h == w().player) return broken("the player was deleted");
    if (w().extras[w().player].car == h) return broken("the vehicle under the player was deleted");
    w().destroy(h);
}
struct Z128 { uint64_t v[16]; };
struct Z64 { uint64_t v[8]; };
int thingMake(const void* queue, const uint8_t* o, uint64_t, void*, void*, Z128 z) {
    if (queue != thingQueue || o[0x50] != 2 || get<uint32_t>(o, 0x70) != 5 || get<uint32_t>(o, 0x7c) == 0) broken("object: wrong options");
    for (const uint64_t v : z.v) if (v) broken("object: the last argument");
    const V fwd = get<V>(o, 0x20), at = get<V>(o, 0x40);
    if (at.w != at.x) broken("object: place");
    w().pending.push_back({w().frameCount + 2, 4, get<uint64_t>(o, 0x60), at, std::atan2(-fwd.x, fwd.y), {}});
    return 3;
}
struct Outfit { uint64_t id; uint32_t variant; };
Outfit outfitFind(uint64_t model, uint32_t variant) {
    if (variant == 0) return {model ^ 0x5555, 0};
    return variant % 9 == 0 ? Outfit{0xabc00000000ull | variant, variant} : Outfit{0xabc00000001, 1}; // another one when it has none
}
void outfitLoad(const Outfit* o, int, uint8_t* result, Z64 z) {
    for (const uint64_t v : z.v) if (v) broken("outfit: the last argument");
    for (int i = 0; i < 64; i++) if (result[i]) broken("outfit: result");
    w().askedOutfits[o->id]++;
}
void outfitFree(const Outfit* o) { if (--w().askedOutfits[o->id] < 0) broken("an outfit was let go too often"); }
bool draftLoad(uint32_t draft, int how, Z64 z) {
    for (const uint64_t v : z.v) if (v) broken("draft: the last argument");
    auto& d = w().drafts[draft & 0xffff];
    if (how != 6 || !d.isTaken || d.pieces.empty()) return broken("draft: cannot be loaded"), false;
    static uint64_t number = 0xd4af700000000;
    d.id = ++number, w().askedOutfits[d.id]++;
    std::memcpy(&w().var<uint8_t>(Fact::Drafts) + (draft & 0xffff) * 0x80, &d.id, 8);
    return true;
}
uint64_t personLook(uint32_t id) {
    alignas(16) static uint8_t look[0x400], outfit[0x200], groups[64][0x80];
    static uint64_t choices[192];
    static const void* list[1] = {outfit};
    for (const Handle h : w().all(3)) {
        if (w().idOf(h) != id) continue;
        const auto& wears = w().extras[h].wears;
        put(look, 0x154, 1u), put(look, 0x158, static_cast<const void*>(list)), put(look, 0x160, static_cast<uint32_t>(wears.size()));
        put(outfit, 0x178, uint64_t{0x0e0e}), put(outfit, 0x180, 3u);
        for (size_t i = 0; i < wears.size(); i++) choices[i] = wears[i], put(groups[i / 3], static_cast<int>(i % 3 * 0x28 + 8), static_cast<const void*>(&choices[i])), put(look, static_cast<int>(0x168 + 8 * (i / 3)), static_cast<const void*>(groups[i / 3]));
        return reinterpret_cast<uint64_t>(look);
    }
    return 0;
}
uint8_t* personMake(const uint8_t* o) {
    if (get<uint16_t>(o, 0) != 1 || get<uint32_t>(o, 4) != 7 || get<uint32_t>(o, 0xc) < 8) broken("person: wrong options");
    const uint32_t place = get<uint32_t>(o, 0xc);
    const auto at = std::ranges::find(modelPlaces, place);
    const V fwd = get<V>(o, 0x20);
    const Handle h = w().make(3, modelKeys[static_cast<size_t>(at - modelPlaces.begin())], get<V>(o, 0x40), std::atan2(-fwd.x, fwd.y), 7);
    if (isUndead(modelKeys[static_cast<size_t>(at - modelPlaces.begin())])) w().extra(h).brawl = 0x2222;
    return w().memory(h);
}
void personPlace(uint8_t* p, uint32_t, bool, uint64_t, int, int, bool, bool, bool) { put(p, 0xe8, get<uint32_t>(p, 0xe8) | 4); }
int32_t personClone(uint8_t* from, int a, int b, int c, int d, int kind, Z64 z) {
    if (locks < 1) broken("copy: without the lock");
    if (a || b || c || d || kind != 6) broken("copy: wrong options");
    for (const uint64_t v : z.v) if (v) broken("copy: the last argument");
    Handle source;
    thingHandle(from, &source, 0);
    const Handle h = w().make(3, w().modelOf(source), w().place(source), 0, 7);
    return h.low ? static_cast<int32_t>(w().idOf(h)) : -1;
}
int32_t pictureAsk(const uint8_t* r) {
    if (get<uint32_t>(r, 8) != 1 || get<uint32_t>(r, 0x10) != 8) broken("picture: wrong request");
    w().askedPictures[get<uint64_t>(r, 0x28)]++;
    return w().pictures++, 5;
}
void pictureFree(int32_t) { if (--w().pictures < 0) broken("a picture was let go too often"); }
void keyboardOpen(const uint8_t* r) {
    if (get<int32_t>(r, 4) != -1 || !get<uint64_t>(r, 8) || !get<uint64_t>(r, 0x18)) broken("keyboard: wrong request");
    w().var<int32_t>(Fact::KeyboardState) = 0;
}
uint64_t noPointer(uint32_t) { return 0; }
uint64_t carMind(uint32_t) { return reinterpret_cast<uint64_t>(w().mind); }
// Parts of vehicles: a list of assets, and a kit that says which of them fit. Three bonnets, two spoilers.
struct Kit {
    alignas(16) uint8_t base[0x2000], list[2][0x40], worn[0x400];
    uint32_t offsets[2][16];
    uint64_t sets[1], wears[64];
    uint32_t slots[2], ids[5], own[2];
} kit;
constexpr uint32_t bonnetSlot = 0x659da09b, spoilerSlot = 0x8cb81681;
void makeKit() {
    kit = {};
    const auto place = [](int i) { return kit.base + 0x100 + 0x80 * i; };
    static constexpr uint32_t ids[] = {0x0010db33, 0x00436abe, 0x11110003, 0x22220001, 0x22220002};
    for (int i = 0; i < 5; i++) {
        uint8_t* const a = place(i);
        put(a, 0x10, static_cast<const void*>(a + 0x40)), a[0x19] = 1, put(a, 0x1c, ids[i]), put(a, 0x4c, i < 3 ? bonnetSlot : spoilerSlot);
        kit.offsets[0][i] = static_cast<uint32_t>(a - kit.base), kit.ids[i] = ids[i];
    }
    for (int i = 5; i < 7; i++) { // two colours for the body
        uint8_t* const a = place(i + 5);
        put(a, 0x10, static_cast<const void*>(a + 0x40)), a[0x19] = 1, put(a, 0x1c, i == 5 ? 0x28fca27bu : 0x79b22037u), put(a, 0x4c, 0x45080836u);
        kit.offsets[0][i] = static_cast<uint32_t>(a - kit.base);
    }
    uint8_t *const set = place(6), *const whole = place(8);
    kit.slots[0] = bonnetSlot, kit.slots[1] = spoilerSlot;
    put(set, 0x10, static_cast<const void*>(set + 0x40));
    put(set, 0x54, 2u), put(set, 0x58, static_cast<const void*>(kit.slots)), put(set, 0x64, 5u), put(set, 0x68, static_cast<const void*>(kit.ids));
    kit.sets[0] = reinterpret_cast<uint64_t>(set);
    // What it came with: a bonnet, when a test wants it so.
    kit.own[0] = 0x22220003, kit.own[1] = 0x11110003;
    put(whole, 0x10, static_cast<const void*>(place(12))), put(place(12), 0x30, static_cast<const void*>(kit.own));
    put(whole, 0x1c, 0x7777u), put(whole, 0x5c, 1u), put(whole, 0x60, static_cast<const void*>(kit.sets));
    kit.offsets[1][0] = static_cast<uint32_t>(whole - kit.base);
    for (int i = 0; i < 2; i++) put(kit.list[i], 0x14, i ? 1u : 7u), put(kit.list[i], 0x18, static_cast<const void*>(kit.offsets[i]));
    w().var<uint8_t*>(Fact::PartTable) = kit.list[0], w().var<uint8_t*>(Fact::KitTable) = kit.list[1], w().var<uint8_t*>(Fact::AssetBase) = kit.base;
}
uint64_t wornParts(uint32_t id) {
    if (!w().hasKit) return 0;
    if (!kit.offsets[0][0]) makeKit();
    for (const Handle h : w().all(2)) {
        if (w().idOf(h) != id) continue;
        uint32_t n = 0;
        put(kit.base + 0x100 + 0x80 * 12, 0x28, w().hasOwnBonnet ? 2u : 0u);
        for (int i = 0; i < 7; i++) if (w().extras[h].parts.contains(get<uint32_t>(kit.base + kit.offsets[0][i], 0x1c))) kit.wears[n++] = reinterpret_cast<uint64_t>(kit.base + kit.offsets[0][i]);
        put(kit.worn, 0x2e0, 0x7777u), put(kit.worn, 0x304, n), put(kit.worn, 0x308, static_cast<const void*>(kit.wears));
        return reinterpret_cast<uint64_t>(kit.worn);
    }
    return 0;
}
// Four seats: at the wheel, in front, and two behind. Without a back, those two are outside: one is at the boot, the other at a
// point that the vehicle does not have.
uint64_t carSeating(uint32_t) {
    alignas(16) static uint8_t own[0x700], seating[0x900], all[0x60], rows[5][0x30], ones[5][0x40], points[5][0x20];
    const bool hasBack = w().hasBackSeats;
    static constexpr int order[] = {2, 0, 4, 1};
    const uint32_t names[] = {0xd4d2e46a, 0xa5e7c55c, hasBack ? 0x0db45630u : 0xb55e9119u, 0x8c981385};
    for (int i = 0; i < 4; i++) {
        const int row = order[i];
        put(points[row], 0xc, names[i]), put(ones[row], 0x10, static_cast<const void*>(points[row])), put(rows[row], 8, static_cast<const void*>(ones[row]));
        seating[0x82c + i] = static_cast<uint8_t>(row);
        put(seating, static_cast<size_t>(0x7e8 + 2 * i), static_cast<int16_t>(i == 3 && !hasBack ? -1 : 10 + i));
    }
    put(all, 0x2c, 5), put(all, 0x30, static_cast<const void*>(rows));
    put(seating, 0, static_cast<const void*>(all)), seating[0x83d] = 4;
    put(own, 0x668, static_cast<const void*>(seating));
    return reinterpret_cast<uint64_t>(own);
}
// A set of moves, once it is loaded: three of them, in two rows.
uint64_t clipSet(uint32_t name) {
    static uint64_t set[16], rows[4], moves[3][3];
    if (name != 0x1bf6ff90 || w().hasNoStrikes) return 0;
    for (uint64_t i = 0; i < 3; i++) moves[i][0] = 0x500 + i, moves[i][2] = i == 0 ? reinterpret_cast<uint64_t>(moves[1]) : 0;
    rows[1] = reinterpret_cast<uint64_t>(moves[0]), rows[3] = reinterpret_cast<uint64_t>(moves[2]);
    set[9] = reinterpret_cast<uint64_t>(rows), set[10] = 4;
    return reinterpret_cast<uint64_t>(set);
}
// How a weapon shoots: its sheet, and the way from who holds it to the pushes.
uint64_t weaponSheet(uint32_t id) {
    static uint64_t what[16], about[16];
    if (!id) return 0;
    about[12] = reinterpret_cast<uint64_t>(w().sheet), what[5] = reinterpret_cast<uint64_t>(about);
    return reinterpret_cast<uint64_t>(what);
}
uint64_t somebody[8];
uint64_t personPart(uint32_t id) {
    alignas(16) static uint8_t part[0x1500];
    if (id != w().idOf(w().player)) return 0;
    put(part, 0x1420, static_cast<const void*>(somebody)), put(part, 0x14c0, 3);
    return reinterpret_cast<uint64_t>(part);
}
// From the hands to the thing in them, to the gun it is, to the times of its moves.
uint64_t personHands(uint32_t id) {
    alignas(16) static uint8_t hands[0x100], held[0x40];
    if (id != w().idOf(w().player)) return broken("asks for the hands of somebody else"), 0;
    const uint32_t gun = w().heldGun.low ? w().idOf(w().heldGun) : 0x1ffff;
    put(hands, 0x90, static_cast<const void*>(held)), put(held, 0x18, gun & 0x1ffff);
    return reinterpret_cast<uint64_t>(hands);
}
uint64_t moveTable[4];
uint64_t thingGun(uint32_t id) {
    alignas(16) static uint8_t part[0x2000], gun[0x800], moves[0x80];
    if (!w().heldGun.low || id != w().idOf(w().heldGun)) return broken("asks for the gun of something else"), 0;
    put(part, 0x1f08, static_cast<const void*>(gun)), put(gun, 0x770, static_cast<const void*>(moves)), put(moves, 0x58, static_cast<const void*>(moveTable));
    return reinterpret_cast<uint64_t>(part);
}
uint64_t moveTime(uint64_t table, uint32_t which) {
    alignas(16) static uint8_t wait[0x20];
    static const void* others[2];
    if (table != reinterpret_cast<uint64_t>(moveTable) || which != 0x297a5e32) return broken("asks for another time"), 0;
    if (!w().hasWait) return 0;
    others[0] = &w().waits[1], others[1] = &w().waits[2];
    put(wait, 8, static_cast<const void*>(&w().waits[0])), put(wait, 0x14, 2u), put(wait, 0x18, static_cast<const void*>(others));
    return reinterpret_cast<uint64_t>(wait);
}
uint64_t heldItem(uint64_t who, int place) {
    alignas(16) static uint8_t weapon[0xc00], states[0x40], state[0x80], pattern[0x40], shots[0x30], item[0x80];
    static uint64_t kind[8], boxes[1];
    if (who != reinterpret_cast<uint64_t>(somebody) || place != 3) return broken("asks for somebody else's weapon"), 0;
    if (!w().extras[w().player].inHand) return 0;
    kind[0] = 8, put(item, 0, static_cast<const void*>(kind + 3)), put(item, 0x40, static_cast<const void*>(weapon));
    put(weapon, 0xba0, static_cast<const void*>(states)), put(states, 0x10, static_cast<const void*>(state)), put(states, 0x28, 1), put(state, 0, static_cast<const void*>(pattern));
    put(pattern, 0x30, static_cast<const void*>(shots)), put(pattern, 0x38, uint16_t{1}), put(shots, 8, static_cast<const void*>(boxes)), put(shots, 0x10, uint16_t{1});
    boxes[0] = reinterpret_cast<uint64_t>(w().box);
    const uint64_t kindOf = World::real(w().live(Fact::RecoilBox));
    std::memcpy(w().box, &kindOf, 8);
    return reinterpret_cast<uint64_t>(item);
}
// The door of a vault: eleven layers may lock it, and it opens to one side only.
uint64_t doorState(uint64_t door) {
    if (const auto g = w().gates.find(door); g != w().gates.end()) return reinterpret_cast<uint64_t>(g->second.state);
    return door == 0xd00d0000d00d ? reinterpret_cast<uint64_t>(w().vaultLocks) : 0;
}
uint64_t doorPart(uint32_t id) {
    for (auto& [key, g] : w().gates)
        if (w().idOf(g.thing) == id) return put(g.part, 0x40, static_cast<const void*>(g.state)), put(g.state, 0x34, g.isLocked ? 1u : 0u), reinterpret_cast<uint64_t>(g.part);
    return 0;
}
void doorLayer(uint64_t state, uint32_t layer, const uint32_t* v, uint32_t) {
    if (locks < 1) broken("door: without the lock");
    for (auto& [key, g] : w().gates)
        if (state == reinterpret_cast<uint64_t>(g.state)) return void(g.isLocked = g.isLocked && !(v[2] & 1));
    if (state != reinterpret_cast<uint64_t>(w().vaultLocks) || layer > 11) return broken("door: which layer?");
    if (v[2] & 1) w().vaultLocks[layer] = 0;
}
alignas(16) uint8_t inventoryBody[0x400], inventoryHead[0x40], inventoryStore[0x80];
int64_t cash;
uint32_t whose;
uint64_t inventory(uint32_t id) { whose = id; return reinterpret_cast<uint64_t>(inventoryHead); }
void weaponGive(uint32_t* request, const uint8_t* contents, const uint8_t* item, const uint8_t*) {
    if (locks < 1) broken("weapon: without the lock");
    if (contents != inventoryBody + 0x190 || !get<uint32_t>(item, 0x64) || get<uint32_t>(item, 0x70) != 0xbc9403c8) broken("weapon: wrong item");
    for (const Handle h : w().all(3)) if (w().idOf(h) == whose) w().extras[h].flags[static_cast<int>(get<uint32_t>(item, 0x64)) | 0x40000000] = true;
    *request = 77;
}
// The parts of a gun: the list of all things with what goes where, the player's own gun with one thing inside that has the
// slots, and the game's texts. The same gun lies at home as well, and comes first in the list.
struct Smith {
    static constexpr uint32_t gun = 0x362c337e, frame = 0x777, camo = 0x06ff21b4, metal = 0x02474cd2;
    struct Type { uint8_t a[0x18]; const uint32_t* slots; uint64_t slotCount; const uint32_t* places; uint64_t placeCount; };
    struct Thing { uint32_t id, a; const Type* type; uint64_t b; uint32_t group, c[3]; uint64_t d[2]; const uint32_t* tags; uint64_t tagCount; uint8_t e[0x20]; };
    struct Owned { uint64_t a; Owned* const* inside; uint64_t count, b, id[2], c; const uint32_t* about; uint32_t slot, state; uint64_t d; int32_t place, e; };
    struct Field { uint32_t kind, a; const uint32_t* value; uint64_t count; };
    struct About { uint32_t id, a[3]; const Field* fields; uint64_t count, b[2]; };
    static_assert(sizeof(Thing) == 0x68 && sizeof(About) == 0x30 && offsetof(Owned, place) == 0x50 && offsetof(Owned, about) == 0x38);

    alignas(16) uint8_t catalog[0x120], group[0x110], files[0x18], file[0x20], inner[0x10], head[0x40];
    uint32_t slots[4][3], place[8][2], tag[8][2][2];
    Type type[8], frameType, plain;
    Thing thing[8];
    Owned owned[2], held[2], part[16];
    Owned *guns[2], *inside[2], *parts[16];
    uint32_t info[24][4];
    About about[2];
    Field field[2];
    uint32_t key;
    uint64_t text[2], entry[2];
    uint32_t lastId;
    std::map<uint32_t, uint32_t> next, idOf;

    void connect(bool isFresh) {
        if (isFresh) {
            static constexpr struct { uint32_t id, group, slot, tags[2]; } all[] = {{0x10, 0xc38fd3ef, 1, {0x1e05e71f, 0xd8fb41ab}}, {0x20, 0xc38fd3ef, 1, {0xd8fb41ab, 5}}, {0x30, 0xc38fd3ef, 2, {5, 0x79ff1c54}},
                {0x38, 0xc38fd3ef, 2, {5, 0x79ff1c54}}, {0x40, 0x2740fceb, camo, {}}, {0x50, 0x2740fceb, metal, {}}, {0x60, 0xdd245b9c, 1, {}}, {frame, 0xc38fd3ef, 0, {}}};
            static constexpr uint32_t has[] = {1, 2, camo, metal};
            for (int i = 0; i < 4; i++) slots[i][0] = has[i];
            for (int i = 0; i < 8; i++) {
                place[i][0] = all[i].slot, tag[i][0][0] = all[i].tags[0], tag[i][1][0] = all[i].tags[1];
                type[i] = {}, type[i].places = place[i], type[i].placeCount = all[i].slot ? 1 : 0;
                if (all[i].id == frame) type[i].slots = slots[0], type[i].slotCount = 4;
                thing[i] = {}, thing[i].id = all[i].id, thing[i].type = &type[i], thing[i].group = all[i].group, thing[i].tags = tag[i][0], thing[i].tagCount = all[i].tags[0] ? 2 : 0;
            }
            key = 0xabc85, field[0] = {0x73186832, 0, &key, 1}, about[0] = {0x20, {}, field, 1, {}};
            put(catalog, 0x58, static_cast<const void*>(thing)), put(catalog, 0x60, uint16_t{8}), put(catalog, 0x110, static_cast<const void*>(about)), put(catalog, 0x118, uint16_t{1});
            std::memset(group, 0x80, 16), group[3] = key & 0x7f, put(group, 0x10 + 0x30, uint64_t{key}), put(group, 0x18 + 0x30, static_cast<const void*>(text));
            text[0] = World::real(w().live(Fact::TextPlain)), text[1] = reinterpret_cast<uint64_t>(" Red Dot" + 1);
            put(head, 8, 1u), put(head, 0x18, 1u), put(head, 0x1c, 1u), put(head, 0x20, static_cast<const void*>(group));
            put(inner, 8, static_cast<const void*>(head)), put(file, 0x10, static_cast<const void*>(inner)), entry[0] = reinterpret_cast<uint64_t>(file);
            uint8_t* const place = reinterpret_cast<uint8_t*>(World::real(w().live(Fact::TextFiles)));
            put(place, 0, static_cast<const void*>(entry)), put(place, 0x10, 1u);
            w().var<uint8_t*>(Fact::ItemCatalog) = catalog;
            w().var<uint32_t>(Fact::GiveFailed) = 9;
            idOf.clear();
        }
        int n = 0;
        for (const auto& [slot, id] : w().gun) {
            if (!idOf[id]) idOf[id] = ++lastId;
            info[n + 4][2] = id, part[n] = {}, part[n].id[0] = 0x1100000000ull * idOf[id] + 7, part[n].id[1] = 3, part[n].about = info[n + 4], part[n].slot = slot, part[n].state = w().gunUsed.contains(id), parts[n] = &part[n], n++;
        }
        info[0][2] = gun, info[1][2] = frame;
        for (int i = 0; i < 2; i++) {
            held[i] = {}, held[i].about = info[1], held[i].id[0] = 0x1122334455667788 + static_cast<uint64_t>(i), held[i].id[1] = 0x99, inside[i] = &held[i];
            owned[i] = {}, owned[i].about = info[0], owned[i].inside = &inside[i], owned[i].count = 1, owned[i].place = i ? 0 : -1, guns[i] = &owned[i];
        }
        held[1].inside = parts, held[1].count = static_cast<uint64_t>(n);
        put(inventoryBody, 8, 0xc0000003u), put(inventoryBody, 0x3b4, 2u), put(inventoryBody, 0x3b8, static_cast<const void*>(guns));
    }
    static uint64_t number(const uint8_t* p) { return uint64_t{get<uint32_t>(p, 0)} << 32 | get<uint32_t>(p, 4); }
    void add(const uint8_t* what) {
        const uint64_t kind = get<uint64_t>(reinterpret_cast<const uint8_t*>(get<uint64_t>(what, 0)), 0x10);
        if (get<uint32_t>(what, 8) != 0x644afcbe) broken("gun: the reason");
        if (kind == 0xd21b3990df027728) {
            if (number(what + 0x2c) != held[1].id[0] || number(what + 0x34) != held[1].id[1] || get<uint32_t>(what, 0x28) != 1) broken("gun: into something else");
            if (next.contains(get<uint32_t>(what, 0x3c))) broken("gun: two parts in one slot");
            next[get<uint32_t>(what, 0x3c)] = get<uint32_t>(what, 0x24);
        } else if (kind == 0x5c1d1191fbc36cf7) {
            const uint32_t id = get<uint32_t>(what, 0x14);
            if (number(what + 0x18) != 0x1100000000ull * idOf[id] + 7 || get<uint64_t>(what, 0x28) != 1) broken("gun: takes something else away");
            std::erase_if(next, [&](const auto& p) { return p.second == id; });
        } else broken("gun: what kind of change?");
    }
} smith;
void gunBegin(Call* c) {
    if (static_cast<uint32_t>(c->in[0]) != 0xc0000003 || static_cast<int>(c->in[2]) != -1 || w().gunLists) broken("gun: begin");
    smith.next = w().gun, w().gunLists++, answer(c, 4);
}
void gunAdd(Call* c) {
    if (static_cast<int>(c->in[0]) != 4 || w().gunLists != 1) return broken("gun: no list is open");
    smith.add(reinterpret_cast<const uint8_t*>(c->in[1]));
}
void gunCommit(Call* c) {
    if (static_cast<int>(c->in[0]) != 4 || w().gunLists-- != 1) broken("gun: hands in what is not open");
    if (w().gunRefuses || smith.next == w().gun) return answer(c, 9);
    std::set<uint32_t> stay;
    for (const auto& [slot, id] : smith.next)
        if (w().gunUsed.contains(id)) stay.insert(id);
    w().gun = smith.next, w().gunUsed = stay, smith.connect(false), answer(c, 1);
}
void gunUse(Call* c) {
    for (const auto& [slot, id] : w().gun)
        if (Smith::number(reinterpret_cast<const uint8_t*>(c->in[1])) == 0x1100000000ull * smith.idOf[id] + 7) w().gunUsed.insert(id);
    smith.connect(false);
}
int64_t moneyCount(uint64_t from, uint32_t kind, uint32_t account) {
    if (from != reinterpret_cast<uint64_t>(inventoryBody) || kind != 0x7c407083 || account != 0x96f2de61) return broken("money: counted in the wrong place"), -1;
    return cash;
}
void moneyGive(uint32_t* request, uint64_t to, const uint8_t* deposit) {
    // This closes the real game: it gets what holds the inventory instead of the inventory.
    if (to != reinterpret_cast<uint64_t>(inventoryBody)) return broken("money: this is not the inventory, the game would close");
    const auto* what = reinterpret_cast<const uint8_t*>(get<uint64_t>(deposit, 0x28));
    if (get<uint64_t>(deposit, 0x10) != 0xbc9403c8 || get<uint64_t>(deposit, 0x18) != 0xe9458527 || get<uint32_t>(deposit, 0x20) != 1 || get<uint32_t>(what, 0) != 0x64c35a35) broken("money: wrong deposit");
    cash = std::min<int64_t>(20000, cash + static_cast<int64_t>(get<float>(what, 4)) * static_cast<int64_t>(w().live(Fact::CashWorth)));
    if (get<uint64_t>(deposit, 0) != World::real(w().live(Fact::MoneyClass))) broken("money: class");
    *request = 5;
    w().calls[Fact::MoneyGive]++;
}

// ---- the user interface engine
void keep(Item* out, Object* object) {
    const auto at = reinterpret_cast<uint64_t>(out);
    if (out->a != ~0ull || out->b != ~0ull || out->c || out->type || out->data) broken("ui: the place for a result was not empty");
    if (at < w().guestStart || at >= w().guestEnd) broken("ui: an object is kept in a place that will go away");
    if (!w().hud->linked.insert(out).second) broken("ui: a second object in the same place");
    out->a = out->b = 0x1234, out->type = 0x48, out->data = reinterpret_cast<uint64_t>(object);
}
bool isOurMovie(uint64_t context) {
    if (context == reinterpret_cast<uint64_t>(&w().hud->root)) return true;
    broken("ui: a call for a movie that is gone");
    return false;
}
using RenderFn = uint64_t (*)(uint64_t);
void again() {
    if (w().reenters) reinterpret_cast<RenderFn>(w().routineAt(Fact::RenderSlot))(w().hud->at());
}
double numberOf(const Item& v) {
    double d = 0;
    if (v.type != 5) broken("ui: wants a number");
    else std::memcpy(&d, &v.data, 8);
    if (!std::isfinite(d)) broken("ui: a number that is none");
    return d;
}
// Success is any number but 0, and not 1 on purpose.
uint8_t uiNew(uint64_t context, Item* out, const char* type, const Item* list, uint32_t count, uint64_t) {
    if (!isOurMovie(context)) return 0;
    if (w().refuseObjects > 0) return w().refuseObjects--, uint8_t{0};
    static const std::map<std::string, uint32_t> known = {{"flash.display.Sprite", 0}, {"flash.display.Shape", 0}, {"flash.text.TextField", 0}, {"Array", 0}, {"flash.geom.Matrix", 0},
                                                          {"flash.filters.DropShadowFilter", 11}};
    const auto k = known.find(type);
    if (k == known.end() || k->second != count || (count && !list)) return broken(std::string("ui: no class ") + type), uint8_t{0};
    auto made = std::make_unique<Object>();
    made->type = type;
    keep(out, made.get());
    w().hud->objects.push_back(std::move(made));
    again();
    return 0x40;
}
uint8_t uiSet(uint64_t context, Object* on, const char* name, Item* v, uint32_t, uint32_t) {
    if (!isOurMovie(context)) return 0;
    if (v->type == 6) on->texts[name] = reinterpret_cast<const char*>(v->data);
    else if (v->type == 2) on->numbers[name] = static_cast<double>(v->data);
    else if (v->type == 5) on->numbers[name] = numberOf(*v);
    else if (!(v->type & 0x40) || std::strcmp(name, "filters") != 0) broken("ui: set with an unknown type");
    return 2;
}
uint8_t uiVariable(uint64_t context, Item* out, const char* name, uint32_t, uint32_t, uint32_t) {
    if (!isOurMovie(context) || std::strcmp(name, "root") != 0) return 0;
    keep(out, &w().hud->root);
    return 8;
}
uint8_t uiGet(uint64_t context, Object* from, const char* name, Item* out, uint32_t, uint32_t) {
    if (!isOurMovie(context) || std::strcmp(name, "graphics") != 0) return 0;
    auto pen = std::make_unique<Object>();
    from->pen = pen.get();
    keep(out, pen.get());
    w().hud->objects.push_back(std::move(pen));
    return 4;
}
std::string color(uint32_t rgb) {
    char text[10];
    snprintf(text, sizeof text, "#%06x", rgb & 0xffffff);
    return text;
}
uint8_t uiCall(uint64_t context, Object* on, Item*, const char* name, Item* list, uint32_t count) {
    if (!isOurMovie(context)) return 0;
    const std::string method = name;
    const auto n = [&](uint32_t i) { if (i >= count) return broken("ui: " + method + " wants more"), 0.0; return numberOf(list[i]); };
    const auto object = [&](uint32_t i) -> Object* { if (i >= count || !(list[i].type & 0x40)) return broken("ui: " + method + " wants an object"), nullptr; return reinterpret_cast<Object*>(list[i].data); };
    char text[200];
    const auto path = [&](const char* format, auto... v) { snprintf(text, sizeof text, format, v...), on->now.path += text; };
    if (method == "addChild" && count == 1) on->children.push_back(object(0));
    else if (method == "removeChild" && count == 1) {
        if (std::erase(on->children, object(0)) != 1) broken("ui: removeChild of a stranger");
    } else if (method == "push") {
        for (uint32_t i = 0; i < count; i++) on->list.push_back(list[i].type & 0x40 ? 0 : numberOf(list[i]));
    } else if (method == "splice" && count == 4) {
        if (on->list.size() != 2 || n(0) != 0 || n(1) != 2) broken("ui: splice");
        on->list = {n(2), n(3)};
    } else if (method == "createGradientBox" && count == 5) on->list = {n(0), n(1), n(2), n(3), n(4)};
    else if (method == "clear") on->figures.clear(), on->defs.clear();
    else if (method == "beginFill" && count == 2) on->now = {"", color(static_cast<uint32_t>(n(0))), n(1), 0, 0, 0, 0};
    else if (method == "beginGradientFill" && count == 5) {
        if (list[0].type != 6 || std::strcmp(reinterpret_cast<const char*>(list[0].data), "linear") != 0) broken("ui: gradient");
        const auto &c = object(1)->list, &a = object(2)->list, &m = object(4)->list;
        static int number;
        const std::string id = "g" + std::to_string(++number);
        snprintf(text, sizeof text, "<linearGradient id='%s' gradientUnits='userSpaceOnUse' x1='%g' y1='0' x2='%g' y2='0'>", id.c_str(), m[3], m[3] + m[0]);
        on->defs += text;
        snprintf(text, sizeof text, "<stop offset='0' stop-color='%s' stop-opacity='%g'/><stop offset='1' stop-color='%s' stop-opacity='%g'/></linearGradient>\n", color(static_cast<uint32_t>(c[0])).c_str(), a[0], color(static_cast<uint32_t>(c[1])).c_str(), a[1]);
        on->defs += text;
        on->now = {"", "url(#" + id + ")", 1, 0, 0, 0, 0};
    } else if (method == "drawRoundRect" && count == 6) {
        const double x = n(0), y = n(1), wd = n(2), ht = n(3), r = std::min({n(4) / 2, wd / 2, ht / 2});
        path("M%g %gh%ga%g %g 0 0 1 %g %gv%ga%g %g 0 0 1 %g %gh%ga%g %g 0 0 1 %g %gv%ga%g %g 0 0 1 %g %gz", x + r, y, wd - 2 * r, r, r, r, r, ht - 2 * r, r, r, -r, r, -(wd - 2 * r), r, r, -r, -r, -(ht - 2 * r), r, r, r, -r);
    } else if (method == "drawEllipse" && count == 4) {
        const double rx = n(2) / 2, ry = n(3) / 2;
        path("M%g %ga%g %g 0 1 0 %g 0a%g %g 0 1 0 %g 0z", n(0), n(1) + ry, rx, ry, 2 * rx, rx, ry, -2 * rx);
    } else if (method == "moveTo" && count == 2) path("M%g %g", n(0), n(1));
    else if (method == "lineTo" && count == 2) path("L%g %g", n(0), n(1));
    else if (method == "endFill") on->figures.push_back(on->now);
    else broken("ui: no method " + method);
    return 0x20;
}

// ---- the game's own routines in the slots
uint64_t scriptRoutine(uint64_t script, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f6) {
    if (script != 0xabc0 || b != 2 || c != 3 || d != 4 || e != 5 || f6 != 6) broken("script: the arguments changed on the way");
    w().originalScripts++;
    return scriptResult;
}
uint64_t renderRoutine(uint64_t) { return w().originalRenders++, renderResult; }
int padRead(int handle, uint8_t* sample) {
    w().originalPads++;
    std::memset(sample, 0, 120);
    const uint32_t buttons = (handle == 1 ? w().buttons : 0) | 0x80000000;
    std::memcpy(sample, &buttons, 4);
    std::memcpy(sample + 4, w().stick, 6);
    if (buttons & 0x100) sample[8] = 255;
    if (buttons & 0x200) sample[9] = 255;
    if (handle == 1) {
        sample[0x34] = static_cast<uint8_t>(w().finger.count);
        put(sample, 0x3c, static_cast<uint16_t>(w().finger.x)), put(sample, 0x3e, static_cast<uint16_t>(w().finger.y)), sample[0x40] = static_cast<uint8_t>(w().finger.id);
    }
    sample[0x4c] = handle == 1;
    return handle < 0 ? -1 : 0;
}

alignas(8) uint8_t playerRecord[0x5f40];
uint8_t* theSearch;
constexpr uint32_t searchNumber = 0x7005, searchSize = 0xb300, searchPlace = 17, searchMark = 0x8060000; // the mark has the bit of a place in use
uint64_t recordOf(uint32_t id) {
    const uint32_t own = w().idOf(w().player);
    return id == own ? reinterpret_cast<uint64_t>(playerRecord) : 0;
}
const std::map<Fact, const void*> routines = {
    {Fact::UiNew, (void*)uiNew}, {Fact::UiSet, (void*)uiSet}, {Fact::UiVariable, (void*)uiVariable}, {Fact::UiGet, (void*)uiGet}, {Fact::UiCall, (void*)uiCall},
    {Fact::LockTake, (void*)lockTake}, {Fact::LockDrop, (void*)lockDrop}, {Fact::ScriptNumber, (void*)scriptNumber}, {Fact::ThingHandle, (void*)thingHandle},
    {Fact::HandleThing, (void*)handleThing}, {Fact::CarMake, (void*)carMake}, {Fact::CarDelete, (void*)removeThing}, {Fact::ThingDelete, (void*)removeThing},
    {Fact::ThingMake, (void*)thingMake}, {Fact::OutfitFind, (void*)outfitFind}, {Fact::OutfitLoad, (void*)outfitLoad}, {Fact::OutfitFree, (void*)outfitFree}, {Fact::DraftLoad, (void*)draftLoad}, {Fact::PersonLook, (void*)personLook},
    {Fact::PersonMake, (void*)personMake}, {Fact::PersonClone, (void*)personClone}, {Fact::PersonPlace, (void*)personPlace}, {Fact::PictureAsk, (void*)pictureAsk}, {Fact::PictureFree, (void*)pictureFree},
    {Fact::KeyboardOpen, (void*)keyboardOpen}, {Fact::WornParts, (void*)wornParts}, {Fact::CarSeating, (void*)carSeating}, {Fact::Handling, (void*)noPointer}, {Fact::CarMind, (void*)carMind}, {Fact::ClipSet, (void*)clipSet}, {Fact::WeaponSheet, (void*)weaponSheet}, {Fact::PersonPart, (void*)personPart}, {Fact::HeldItem, (void*)heldItem}, {Fact::PersonHands, (void*)personHands}, {Fact::ThingGun, (void*)thingGun}, {Fact::MoveTime, (void*)moveTime}, {Fact::DoorState, (void*)doorState}, {Fact::DoorLayer, (void*)doorLayer}, {Fact::DoorPart, (void*)doorPart}, {Fact::Inventory, (void*)inventory},
    {Fact::WeaponGive, (void*)weaponGive}, {Fact::MoneyGive, (void*)moneyGive}, {Fact::MoneyCount, (void*)moneyCount}, {Fact::PlayerRecord, (void*)recordOf}};

}

// ---- on this computer: what the game calls by an address is looked up
#ifdef SIM_NATIVE
namespace {
void playerWhole(Call* c);
template <uint32_t i> void one(Call* c) { dispatch(c, i); }
template <uint32_t... i> void fillNatives(uint64_t* live, std::integer_sequence<uint32_t, i...>) { ((live[i] = reinterpret_cast<uint64_t>(one<i>)), ...); }
}

// The loader gives our code addresses of the game. The first time that it runs they become the ones of this computer.
void makeReal(chancla::Link& l) {
    static uint64_t natives[chancla::factCount];
    if (!natives[1]) fillNatives(natives, std::make_integer_sequence<uint32_t, chancla::factCount>());
    for (uint32_t i = 0; i < chancla::factCount; i++) {
        const auto fact = static_cast<Fact>(i);
        if (!l.live[i] || l.live[i] != w().live(fact) || w().version.rows[i].kind == chancla::Kind::Number) continue; // missing, or done
        const auto r = routines.find(fact);
        l.live[i] = fact == Fact::PlayerHandle ? reinterpret_cast<uint64_t>(playerWhole) : w().version.rows[i].kind == chancla::Kind::Native ? natives[i] : r != routines.end() ? reinterpret_cast<uint64_t>(r->second) : World::real(l.live[i]);
    }
}

// The bytes that the loader writes to the unused end of the code, one instruction after another.
uint64_t runBytes(uint64_t at, uint64_t rdi) {
    uint64_t r[16] = {}, stack[32] = {};
    int top = 31; // the return address is there
    enum { ax, cx, dx, bx, sp, bp, si, di, r8, r9 };
    r[di] = rdi, r[bx] = 0xb0b, r[si] = 0x515, r[dx] = 0xd0d;
    const auto byte = [&](uint64_t p) { return *reinterpret_cast<const uint8_t*>(World::real(p)); };
    const auto word = [&](uint64_t p) { int32_t v; std::memcpy(&v, reinterpret_cast<const void*>(World::real(p)), 4); return v; };
    bool isEqual = false, isNegative = false;
    for (int steps = 0; steps < 100; steps++) {
        const uint8_t a = byte(at), b = byte(at + 1), c = byte(at + 2);
        if (a >= 0x50 && a <= 0x57) stack[--top] = r[a - 0x50], at++;
        else if (a >= 0x58 && a <= 0x5f) r[a - 0x58] = stack[top++], at++;
        else if (a == 0x48 && b == 0xb8) std::memcpy(&r[ax], reinterpret_cast<const void*>(World::real(at + 2)), 8), at += 10;
        else if (a == 0x48 && b == 0x89 && c == 0xe7) r[di] = 1, at += 3; // the stack, where the name is
        else if (a >= 0xb8 && a <= 0xbf) r[a - 0xb8] = static_cast<uint32_t>(word(at + 1)), at += 5;
        else if (a == 0x31 && b == 0xd2) r[dx] = 0, at += 2;
        else if (a == 0x89 && b == 0xc3) r[bx] = static_cast<uint32_t>(r[ax]), at += 2;
        else if (a == 0x89 && b == 0xdf) r[di] = static_cast<uint32_t>(r[bx]), at += 2;
        else if (a == 0x41 && b == 0x89 && c == 0xd8) r[r8] = static_cast<uint32_t>(r[bx]), at += 3;
        else if (a == 0x45 && b == 0x31 && c == 0xc9) r[r9] = 0, at += 3;
        else if (a == 0x85 && b == 0xc0) isNegative = static_cast<int32_t>(r[ax]) < 0, at += 2;
        else if (a == 0x78) at += 2 + static_cast<uint64_t>(static_cast<int64_t>(isNegative ? static_cast<int8_t>(b) : 0));
        else if (a == 0x48 && b == 0x3d) isEqual = r[ax] == static_cast<uint64_t>(static_cast<int64_t>(word(at + 2))), at += 6;
        else if (a == 0x75) at += 2 + static_cast<uint64_t>(static_cast<int64_t>(isEqual ? 0 : static_cast<int8_t>(b)));
        else if (a == 0x48 && b == 0x89 && c == 0x00) SimConsole::current->tell(r[ax], r[ax]), at += 3;
        else if (a == 0xff && b == 0xd0) {
            if ((31 - top) % 2 == 0) broken("way in: the stack is not straight at a call"); // it began 8 off
            char name[9] = {};
            if (r[di] == 1) std::memcpy(name, &stack[top], 8);
            r[ax] = SimConsole::current->systemCall(r[ax], name, r[di], r[si], r[dx], r[cx], r[r8], r[r9]);
            r[cx] = r[dx] = r[si] = r[di] = r[r8] = r[r9] = 0xdead; // a call may change all of these
            at += 2;
        } else if (a == 0xe9) {
            at += 5 + static_cast<uint64_t>(static_cast<int64_t>(word(at + 1)));
            if (top != 31 || r[bx] != 0xb0b || r[di] != rdi || r[si] != 0x515 || r[dx] != 0xd0d) broken("way in: something was not put back");
            return at;
        } else {
            char text[60];
            snprintf(text, sizeof text, "way in: %02x %02x %02x is not known", a, b, c);
            return broken(text), 0;
        }
    }
    return broken("way in: no end"), 0;
}

namespace {
// lea rdi, lock; call; mov rdi, player: only the call is looked at, as only that is ever changed.
void playerWhole(Call* c) {
    const uint64_t call = w().live(Fact::FrameCall), lock = w().live(Fact::GameLock);
    for (uint64_t to = call;;) {
        int32_t far;
        std::memcpy(&far, reinterpret_cast<const void*>(World::real(to + 1)), 4);
        to += 5 + static_cast<uint64_t>(static_cast<int64_t>(far));
        if (to == w().live(Fact::LockTake)) { lockTake(lock); break; }
        if (enterFrame(to, lock)) break; // our own entry takes the lock first
        if (*reinterpret_cast<const uint8_t*>(World::real(to)) == 0xe9) continue; // the jump of a repacked copy
        if (runBytes(to, lock) != w().live(Fact::LockTake)) broken("way in: it does not go on to the lock");
        lockTake(lock);
        break;
    }
    playerHandle(c);
}
}
uint64_t realLockTake(uint64_t lock) { return lockTake(lock); }
void realLockDrop(uint64_t lock) { lockDrop(lock); }
#endif

// What a slot leads to: the game's own routine, ours, or that of another tool.
uint64_t World::routineAt(Fact slot) { return original(var<uint64_t>(slot)); }
uint64_t original(uint64_t v) {
#ifdef SIM_NATIVE
    const auto routine = [&](Fact slot) { return w().version.live(w().version.rows[static_cast<int>(slot)].extra, World::base); };
    if (v == library) return reinterpret_cast<uint64_t>(padRead);
    if (v == routine(Fact::ScriptSlot)) return reinterpret_cast<uint64_t>(scriptRoutine);
    if (v == routine(Fact::RenderSlot)) return reinterpret_cast<uint64_t>(renderRoutine);
    if (const uint64_t ours = entryBehind(v)) return ours;
#endif
    return v;
}

World& world() {
    static World* const one = new World;
    return *one;
}

Movie::Movie(const char* p, int children) : path(p) {
    root.type = "root";
    put(holder, 0xc0, movie);
    put(movie, 0x18, &root);
    put(movie, 0x48, definition);
    put(movie, 0x58, stage);
    put(definition, 0x68, path.c_str());
    put(stage, 0xd8, slot);
    put(slot, 0, rootNode);
    put(rootNode, 0xe0, static_cast<uint64_t>(children));
}

// VERSION=01.002.001 runs every test in a game of that version.
static const chancla::Version& chosenVersion() {
    const char* const name = getenv("VERSION");
    for (const chancla::Version& v : chancla::versions)
        if (!name || std::strcmp(v.name, name) == 0) return v;
    printf("no version %s\n", name), exit(2);
}

World::World() : version(chosenVersion()) {
#ifdef SIM_NATIVE
    void* const all = mmap(reinterpret_cast<void*>(memory_), version.codeSize + dataSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
#else
    void* const all = mmap(reinterpret_cast<void*>(base), version.codeSize + dataSize, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
    mmap(reinterpret_cast<void*>(library), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
    stub(library, (void*)padRead);
#endif
    if (all != reinterpret_cast<void*>(memory_)) perror("sim: no place for the game"), exit(1);
    for (int k = 2; k < 5; k++) items[k] = static_cast<uint8_t*>(aligned_alloc(4096, 3200 * entitySize));
    (void)flags, (void)keyboardState;
}

// ---- what the police do
namespace {
struct PoliceList {
    alignas(8) uint8_t top[0x180], answer[2][0x88], stage[4][0x38], unit[5][0x78], rule[13][0x20], named[4][0x18], pool[0x30], turn[3][4][0x10];
    const void* inner[3][3];
} policeData;
uint8_t* rule(int i, chancla::Fact kind, int from, int to) {
    uint8_t* const r = policeData.rule[i];
    put(r, 0, World::real(world().live(kind))), put(r, 0x14, 3), put(r, 0x18, from), put(r, 0x1c, to);
    return r;
}
uint8_t* rules(int i, chancla::Fact kind, int row, std::initializer_list<const void*> all) {
    uint8_t* const r = policeData.rule[i];
    std::copy(all.begin(), all.end(), policeData.inner[row]);
    put(r, 0, World::real(world().live(kind))), put(r, 0x10, static_cast<const void*>(policeData.inner[row])), put(r, 0x18, static_cast<uint16_t>(all.size()));
    return r;
}
void some(uint8_t* at, size_t first, const void* what, int count) { put(at, first, what), put(at, first + 8, static_cast<uint16_t>(count)); }
bool isTrue(const uint8_t* r, int stars) {
    if (!r) return true;
    const uint64_t kind = get<uint64_t>(r, 0);
    if (kind == World::real(world().live(chancla::Fact::StarsBetween))) return stars >= get<int>(r, 0x18) && stars <= get<int>(r, 0x1c);
    const bool isAll = kind == World::real(world().live(chancla::Fact::AllOf));
    if (!isAll && kind != World::real(world().live(chancla::Fact::AnyOf))) return isAll || get<int>(r, 0x18) != 5; // another kind of question
    const auto* const inner = reinterpret_cast<const uint8_t* const*>(get<uint64_t>(r, 0x10));
    for (int i = 0; i < get<uint16_t>(r, 0x18); i++)
        if (isTrue(inner[i], stars) != isAll) return !isAll;
    return isAll;
}
}
// The list of deeds: one group for somebody else, one for everybody, as the game lays them out.
uint32_t* World::Fit::time(uint32_t kind) {
    for (uint32_t k = 0; k < *reinterpret_cast<uint32_t*>(list + 0x10); k++)
        if (auto* const one = reinterpret_cast<uint32_t*>(room + 0x28 + 8 * k); one[1] == kind) return one;
    return nullptr;
}
void World::makeFit() {
    const uint32_t owners[] = {0x072b3ff4, 0xd058819f}, stats[] = {0x25350e5c, 0xb3634b85};
    for (int i = 0; i < 2; i++) {
        Fit& o = fit.one[i] = {};
        put(o.object, 0x0c, owners[i]), put(o.object, 0x14, stats[i]), put(o.object, 0x50, static_cast<const void*>(o.record)), put(o.object, 0x60, 1000000u), put(o.object, 0x81, static_cast<uint8_t>(1));
        put(o.record, 8, owners[i]), put(o.record, 8 + 0x68, static_cast<const void*>(o.list));
        o.number(4) = 1, o.number(8) = 1, o.number(0x18) = 55, o.number(0x1c) = 2; // normal weight, on the first level of everything
        put(o.list, 8, static_cast<const void*>(o.room)), put(o.list, 0x10, 2u), put(o.room, 8, 16u);
        const uint32_t times[] = {1000500, 1, 900000, 9}; // strength soon falls, the last meal was 28 hours ago
        std::memcpy(o.room + 0x28, times, sizeof times);
        for (const auto& [which, v] : {std::pair{0, 90}, {1, 80}, {3, 90}, {14, 60}, {27, 100}, {28, 100}, {29, 40}, {30, 100}, {31, 100}, {33, 100}}) ranks[{71 + i, which}] = v, bodyRanks[which] = v;
    }
    uint8_t* const at = &var<uint8_t>(Fact::FitnessMemory);
    put(at, 0, static_cast<const void*>(&fit)), put(at, 0x38, static_cast<uint64_t>(sizeof fit));
}
void World::makeDeeds() {
    using chancla::Fact;
    if (!version.rows[static_cast<int>(Fact::ProfileData)].address) return;
    static uint8_t all[0x1c0], data[0x80], kinds[0x190];
    auto &others = otherDeeds; auto &deeds = allDeeds;
    std::memset(all, 0, sizeof all), std::memset(data, 0, sizeof data), std::memset(kinds, 0x80, sizeof kinds), std::memset(others, 0x80, sizeof others), std::memset(deeds, 0x80, sizeof deeds);
    const auto deed = [](uint8_t* group, int i, uint32_t id, float amount, uint32_t up, uint32_t text, uint32_t flags, uint8_t isOff = 0) {
        uint8_t* const p = group + 16 + i * 0x1c;
        group[i] = id & 0x7f, put(p, 0, id), put(p, 4, amount), put(p, 8, up), put(p, 12, 0u), put(p, 16, text), put(p, 20, flags), put(p, 24, isOff);
    };
    const auto kind = [](int i, uint32_t id, uint32_t groups, uint8_t* first) {
        uint8_t* const p = kinds + 16 + i * 0x18;
        kinds[i] = id & 0x7f, put(p, 0, id), put(p, 8, groups), put(p, 16, static_cast<const void*>(first));
    };
    deed(others, 2, 0x900, -1, 0, 1, 0);
    deed(deeds[0], 1, 0x101, -30, 0, 7, 0), deed(deeds[0], 5, 0x102, -2, 0, 0, 0), deed(deeds[0], 9, 0x103, -3, 0, 7, 0x200000), deed(deeds[0], 15, 0x104, -1, 0, 7, 0, 1);
    deed(deeds[1], 0, 0x105, -5, 0, 7, 4), deed(deeds[1], 3, 0x106, 4, 0, 7, 0), deed(deeds[1], 4, 0x107, 2, 1, 7, 0), deed(deeds[1], 15, 0x108, 1.5f, 0, 7, 0x1000);
    kind(3, 0x12345678, 1, others), kind(11, 0xe4df46d5, 2, deeds[0]);
    put(data, 0, 1u), put(data, 8, static_cast<const void*>(kinds)), put(all, 0x140, static_cast<const void*>(data)), put(all, 0x178, 0x1000u);
    var<uint8_t*>(Fact::ProfileData) = all;
}
// As the game does it: a deed that is switched off is as if it had not happened, and every other one is shown.
void World::doDeed(uint32_t who, uint32_t deed) {
    const auto p = profiles.find(who);
    const auto level = [&] { const float n = p->second.number; return n <= -130 ? 2 : n <= -61 ? 4 : n <= -20 ? 5 : 7; };
    for (int i = 0; i < 32 && p != profiles.end(); i++) {
        const uint8_t* const at = allDeeds[i / 16] + 16 + i % 16 * 0x1c;
        if (allDeeds[i / 16][i % 16] & 0x80 || get<uint32_t>(at, 0) != deed || get<uint8_t>(at, 24) & 1) continue;
        const int before = level();
        if (p->second.stage != 3) p->second.number += get<float>(at, 4);
        told.push_back({who, deed, before, level(), p->second.stage});
    }
}
bool World::hasPoliceList() const { return version.rows[static_cast<int>(chancla::Fact::PoliceAnswers)].address != 0; }
void World::makePoliceList() {
    using chancla::Fact;
    if (!hasPoliceList()) return;
    auto& d = policeData;
    d = {};
    const auto turn = [&](int row, int i, uint32_t to, const void* when) { put(d.turn[row][i], 0, to), put(d.turn[row][i], 8, when); };
    const auto unit = [&](int i, const void* when) { put(d.unit[i], 0, 100 + i), put(d.unit[i], 0x50, when); };
    // Another kind of question has the same numbers in the same places.
    uint8_t* const other = rule(0, Fact::AllOf, 5, 5);
    put(other, 0, World::real(world().live(Fact::StarsBetween)) + 0x100);
    uint8_t* const five = rules(2, Fact::AnyOf, 0, {other, rules(3, Fact::AllOf, 1, {rule(4, Fact::StarsBetween, 5, 5), nullptr})});
    turn(0, 0, 11, rule(5, Fact::StarsBetween, 1, 1)), turn(0, 1, 12, rule(6, Fact::StarsBetween, 2, 4)), turn(0, 2, 13, five), turn(0, 3, 0, reinterpret_cast<const void*>(3));
    turn(1, 0, 12, rule(7, Fact::StarsBetween, 0, 4)), turn(2, 0, 13, five), turn(2, 1, 14, rule(8, Fact::StarsBetween, 6, 6));
    unit(0, nullptr), unit(1, rule(9, Fact::StarsBetween, 2, 5)), unit(2, rule(10, Fact::StarsBetween, 5, 5)), unit(3, rule(11, Fact::StarsBetween, 0, 5)), unit(4, rule(12, Fact::StarsBetween, 5, 6));
    for (int i = 0; i < 3; i++) put(d.stage[i], 4, 11 + i), some(d.stage[i], 0x10, d.unit[i], i ? 1 : 2);
    some(d.stage[2], 0x20, d.turn[1], 1);
    put(d.answer[0], 0x38, 0xabcdefu), some(d.answer[0], 0x18, d.turn[0], 3), some(d.answer[0], 0x28, d.stage, 3);
    put(d.answer[1], 0x20, uint16_t{7}), put(d.answer[1], 0x28, uint64_t{5}), put(d.answer[1], 0x30, uint16_t{2}); // a count, and nothing there
    put(d.named[0], 8, static_cast<const void*>(d.named[3])), some(d.named[3], 0, d.turn[2], 2);
    put(d.named[1], 8, static_cast<const void*>(d.unit[4]));
    some(d.named[2], 8, d.unit[3], 1);
    some(d.top, 0x168, d.answer, 2), some(d.top, 0x128, d.named[0], 1), some(d.top, 0x158, d.named[1], 1), some(d.top, 0x110, d.named[2], 1);
    var<uint8_t*>(Fact::PoliceAnswers) = d.top;
    var<uint8_t*>(Fact::PoliceNow) = d.pool;
    var<int>(Fact::PoliceNobodyFrom) = 6, var<int>(Fact::PoliceMoreUpTo) = 5;
    // The searches: twenty places, and the one for the player is far down.
    static uint8_t searches[20 * searchSize];
    static uint32_t marks[20];
    std::fill(std::begin(searches), std::end(searches), uint8_t{0}), std::fill(std::begin(marks), std::end(marks), 0x40000u);
    marks[searchPlace] = searchMark, theSearch = searches + searchPlace * searchSize;
    put(theSearch, 0x2c2c, searchNumber);
    std::memset(playerRecord, 0, sizeof playerRecord), put(playerRecord, 0x56c0, 0x1ffffu);
    put(d.pool, 0, static_cast<const void*>(searches)), put(d.pool, 8, static_cast<uint32_t>(searchSize)), put(d.pool, 0xc, 20u), put(d.pool, 0x20, static_cast<const void*>(marks)), put(d.pool, 0x28, 0x8000000u);
}
int World::searchStars() { return get<int>(theSearch, 0xb214); }
// As the game's native does it, up to its jump at the end. The arguments of a script lie right before the place of the answer.
int World::starsShown(bool isOwn) {
    alignas(16) uint8_t told[0x70] = {};
    uint64_t cells[4] = {isOwn ? searchNumber : searchNumber + 1, reinterpret_cast<uint64_t>(told), 0, 0xbad};
    const bool isThere = stars > 0;
    if (isThere) put(told, 0x4c, isOwn ? searchStars() : 5);
    cells[3] = isThere;
    const uint64_t jump = live(Fact::LawAnswer), lock = live(Fact::GameLock);
    const int before = locks;
#ifdef SIM_NATIVE
    lockTake(lock);
    int32_t far;
    std::memcpy(&far, reinterpret_cast<const void*>(real(jump + 1)), 4);
    const uint64_t to = jump + 5 + static_cast<uint64_t>(static_cast<int64_t>(far));
    if (to == live(Fact::LockDrop)) lockDrop(lock);
    else if (!enterLaw(to, lock, &cells[3])) broken.push_back("law answer: it leads nowhere");
#else
    lockTake(lock);
    reinterpret_cast<void (*)(uint64_t, uint64_t, uint64_t*)>(real(jump))(lock, 0x515, &cells[3]);
#endif
    if (locks != before || cells[3] != isThere || cells[2] != 0) broken.push_back("law answer: something was not put back");
    return get<int>(told, 0x4c);
}
// The search gets the stars of the player when they change, and again with each crime.
void World::searchFrame() {
    if (!hasPoliceList()) return;
    if (stars != starsBefore || frameCount % 100 == 0) put(theSearch, 0xb214, stars), starsBefore = stars;
    put(playerRecord, 0x5efc, stars), put(playerRecord, 0x56c0, stars > 0 ? searchMark | searchPlace : 0x1ffffu);
}
bool World::policeCome(int stars) {
    const auto& d = policeData;
    const int nobodyFrom = policeNumbers().first;
    if (nobodyFrom && stars >= nobodyFrom) return false;
    for (int i = 0; i < 3; i++) {
        if (!isTrue(reinterpret_cast<const uint8_t*>(get<uint64_t>(d.turn[0][i], 8)), stars)) continue;
        const uint8_t* const s = d.stage[get<int>(d.turn[0][i], 0) - 11];
        const auto* const units = reinterpret_cast<const uint8_t*>(get<uint64_t>(s, 0x10));
        for (int u = 0; units && u < get<uint16_t>(s, 0x18); u++)
            if (isTrue(reinterpret_cast<const uint8_t*>(get<uint64_t>(units + 0x78 * u, 0x50)), stars)) return true;
        return false;
    }
    return false;
}
std::pair<int, int> World::policeNumbers() {
    using chancla::Fact;
    return world().hasPoliceList() ? std::pair{world().var<int>(Fact::PoliceNobodyFrom), world().var<int>(Fact::PoliceMoreUpTo)} : std::pair{6, 5};
}
std::vector<uint8_t> World::policeList() { const auto* const p = reinterpret_cast<const uint8_t*>(&policeData); return {p, p + sizeof policeData}; }
void World::dropPoliceUnits() { put(policeData.stage[2], 0x10, uint64_t{0}); }

void World::stub(uint64_t address, const void* function, uint32_t number) {
    uint8_t code[] = {0xbe, 0, 0, 0, 0, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    std::memcpy(code + 1, &number, 4), std::memcpy(code + 7, &function, 8);
    const size_t from = number ? 0 : 5; // routines keep their second argument
    std::memcpy(reinterpret_cast<void*>(address == library ? address : real(address)), code + from, sizeof code - from);
}

void World::restoreCode() {
    std::memset(reinterpret_cast<void*>(memory_), 0x90, 0x100);
    std::memset(reinterpret_cast<void*>(real(version.live(version.room, base))), 0, 0x400);
    // Natives lie close together. Each has its id inside of itself, some across the border of two parts.
    std::set<uint64_t> starts;
    for (uint32_t i = 0; i < chancla::factCount; i++)
        if (version.rows[i].kind == chancla::Kind::Native || version.rows[i].kind == chancla::Kind::Routine) starts.insert(live(static_cast<Fact>(i)));
    std::set<uint64_t> used;
    const auto take = [&](uint64_t from, uint64_t size) {
        for (uint64_t x = from; x < from + size; x++) if (used.contains(x)) return false;
        for (uint64_t x = from; x < from + size; x++) used.insert(x);
        return true;
    };
    for (uint32_t i = 0; i < chancla::factCount; i++)
        if (version.rows[i].kind == chancla::Kind::Native || version.rows[i].kind == chancla::Kind::Routine) take(live(static_cast<Fact>(i)), i == static_cast<uint32_t>(Fact::PlayerHandle) ? 0x70 : 20);
    for (uint32_t i = 0; i < chancla::factCount; i++) {
        const auto fact = static_cast<Fact>(i);
        const chancla::FactRow& row = version.rows[i];
        if (!row.address) continue; // not known in this version
        if (const auto r = routines.find(fact); r != routines.end()) stub(live(fact), r->second);
        if (row.kind != chancla::Kind::Native) continue;
        if (fact != Fact::PlayerHandle) stub(live(fact), (void*)dispatch, i);
        const auto next = starts.upper_bound(live(fact));
        const uint64_t room = next == starts.end() ? 0x10000 : *next - live(fact);
        const uint64_t at = live(fact) + (i % 3 == 0 && room > 0x410 ? 0x3fa : fact == Fact::PlayerHandle || room > 0x90 ? 0x7a : 0x20);
        if (!take(at, 10)) printf("sim: no room for an id\n"), exit(1);
        idAt[i] = at + 2;
        const uint8_t movabs[] = {0x48, 0xb9};
        std::memcpy(reinterpret_cast<void*>(real(at)), movabs, 2);
        std::memcpy(reinterpret_cast<void*>(real(at + 2)), &row.extra, 8);
    }
    // push rbx; mov rbx, rdi; jump. lea rdi, lock; call lock_take; mov rdi, [player]; mov rdi, rbx; call ours; pop; ret
    const uint64_t start = live(Fact::PlayerHandle), call = live(Fact::FrameCall);
    auto* p = reinterpret_cast<uint8_t*>(real(start));
    const uint8_t head[] = {0x53, 0x48, 0x89, 0xfb, 0xeb, static_cast<uint8_t>(call - 7 - (start + 6))};
    std::memcpy(p, head, sizeof head);
    p = reinterpret_cast<uint8_t*>(real(call - 7));
    const auto far = [](uint64_t to, uint64_t from) { return static_cast<int32_t>(static_cast<int64_t>(to - from)); };
    const uint8_t lea[] = {0x48, 0x8d, 0x3d}, mov[] = {0x48, 0x8b, 0x3d}, tail[] = {0x48, 0x89, 0xdf, 0x48, 0xb8}, after[] = {0xff, 0xd0, 0x5b, 0xc3};
    std::memcpy(p, lea, 3), put(p, 3, far(live(Fact::GameLock), call));
    p[7] = 0xe8, put(p, 8, far(version.live(version.rows[static_cast<int>(Fact::FrameCall)].extra, base), call + 5));
    std::memcpy(p + 12, mov, 3), put(p, 15, far(live(Fact::PlayerPointer), call + 12));
    std::memcpy(p + 19, tail, 5), put(p, 24, (void*)playerHandle), std::memcpy(p + 32, after, 4);

    if (const uint64_t jump = live(Fact::LawAnswer)) {
        if (!take(jump, 5)) printf("sim: no room for the jump\n"), exit(1);
        p = reinterpret_cast<uint8_t*>(real(jump));
        p[0] = 0xe9, put(p, 1, far(version.live(version.rows[static_cast<int>(Fact::LawAnswer)].extra, base), jump + 5));
    }

    stub(version.live(version.rows[static_cast<int>(Fact::ScriptSlot)].extra, base), (void*)scriptRoutine);
    stub(version.live(version.rows[static_cast<int>(Fact::RenderSlot)].extra, base), (void*)renderRoutine);
    const uint64_t jump = version.live(version.rows[static_cast<int>(Fact::PadSlot)].extra, base);
    const auto distance = static_cast<int32_t>(live(Fact::PadSlot) - (jump + 6));
    const uint8_t indirect[] = {0xff, 0x25};
    std::memcpy(reinterpret_cast<void*>(real(jump)), indirect, 2);
    std::memcpy(reinterpret_cast<void*>(real(jump + 2)), &distance, 4);
}

void World::writeTable(bool isThere) {
    const uint64_t table = base + version.codeSize + 0x1240;
    std::set<uint64_t> starts;
    for (uint64_t at = 0x2000; starts.size() < 3000; at += 0x5000) starts.insert(at);
    for (const chancla::FactRow& row : version.rows) {
        if (row.address && (row.kind == chancla::Kind::Routine || row.kind == chancla::Kind::Native)) starts.insert(row.address - version.image);
        if (row.address && row.kind == chancla::Kind::Slot) starts.insert(row.extra - version.image);
    }
    std::vector<int32_t> rows = {0x3b031b01, 0, static_cast<int32_t>(starts.size())};
    for (const uint64_t s : starts) rows.push_back(static_cast<int32_t>(static_cast<int64_t>(s - (table - base)))), rows.push_back(0);
    if (!isThere) rows.assign(rows.size(), 0);
    std::memcpy(reinterpret_cast<void*>(real(table)), rows.data(), rows.size() * 4);
    // Something that begins like the table but is none.
    const int32_t fake[] = {0x3b031b01, 0, 5000, 1, 2, 3};
    std::memcpy(reinterpret_cast<void*>(real(table - 0x100)), fake, sizeof fake);
}

void World::reset() {
#ifdef SIM_NATIVE
    forgetRooms();
#endif
    std::memset(reinterpret_cast<void*>(real(base + version.codeSize)), 0, dataSize);
    restoreCode();
    writeTable(true);
    var<uint64_t>(Fact::ScriptSlot) = version.live(version.rows[static_cast<int>(Fact::ScriptSlot)].extra, base);
    var<uint64_t>(Fact::RenderSlot) = version.live(version.rows[static_cast<int>(Fact::RenderSlot)].extra, base);
    var<uint64_t>(Fact::PadSlot) = library;
    var<uint64_t>(Fact::PlayerPointer) = 0x7000;
    for (int k = 2; k < 5; k++) {
        std::memset(items[k], 0, 3200 * entitySize), std::memset(tags[k], 0, sizeof tags[k]), std::memset(lists[k], 0, sizeof lists[k]);
        put(lists[k], 0, items[k]), put(lists[k], 8, static_cast<uint32_t>(entitySize)), put(lists[k], 0xc, static_cast<uint32_t>(slotsEach[k])), put(lists[k], 0x20, &tags[k][0]), put(lists[k], 0x28, sound);
        *reinterpret_cast<uint8_t**>(real(live(Fact::Things)) + 8 * static_cast<uint64_t>(k)) = lists[k];
        if (k == 4 && version.rows[static_cast<int>(Fact::HeldThings)].address) var<uint8_t*>(Fact::HeldThings) = lists[k];
    }
    std::memset(scriptBodies, 0, sizeof scriptBodies), std::memset(scriptPointers, 0, sizeof scriptPointers);
    for (uint32_t i = 0; i < 3; i++) {
        put(scriptBodies[i], 0, real(live(Fact::ScriptClass))), put(scriptBodies[i], 0x350, 12 - i), put(scriptBodies[i], 0x380, uint64_t{1}), scriptBodies[i][0x34c] = i == 2 ? 7 : 1;
        scriptPointers[i * 3 + 1] = reinterpret_cast<uint64_t>(scriptBodies[i]);
    }
    var<uint64_t*>(Fact::ScriptList) = scriptPointers;
    std::memset(thingQueue, 0, sizeof thingQueue), put(thingQueue, 0x1c, 9u);
    var<uint8_t*>(Fact::ThingQueue) = thingQueue;
    std::memset(handleTable, 0, sizeof handleTable), put(handleTable, 0xc, 2000u), put(handleTable, 0x10, 100u);
    var<uint8_t*>(Fact::HandlesA) = var<uint8_t*>(Fact::HandlesB) = handleTable;
    var<uint32_t>(Fact::ModelPlaces) = 1;
    var<int32_t>(Fact::KeyboardState) = 99;
    var<V>(Fact::CameraAhead) = {0, 1, 0, 0};
    var<int32_t>(Fact::Clock) = 9;
    put(inventoryHead, 0x18, inventoryBody), put(inventoryBody, 0x10, inventoryStore), put(inventoryStore, 0x70, uint64_t{1});
    cash = 146;
    gun = {{1, 0x10}, {2, 0x30}}, gunUsed = {0x10, 0x30}, gunRefuses = false, gunLists = 0;
    smith.connect(true);
    modelKeys.clear(), modelPlaces.clear(), modelKeys.reserve(4000), modelPlaces.reserve(4000);
    isPlaying = true, isPaused = isInScene = false, frameCount = 0, buttons = seenByGame = wasSeen = 0, jumpButton = 0x4000, running = 0, locks = 0, gameSpeed = 1;
    const uint8_t rest[] = {128, 128, 128, 128, 0, 0};
    std::memcpy(stick, rest, 6);
    finger = {};
    extras.clear(), pending.clear(), noModel.clear(), calls.clear(), last.clear(), askedModels.clear(), askedOutfits.clear(), askedPictures.clear(), spritePlaces.clear();
    pictures = spritesShown = 0;
    player = make(3, 0xfbf1dae41545b75d, {100, 200, ground + 1}, 0, 7);
    extras[player].proofs = 0x12;
    lucia = make(3, 0x6b13b6b43f959856, {130, 200, ground + 1}, 0, 7);
    isOnline = isOnlineAlways = false, scoreMost = 17010, rampsAreTurned = rampsHaveNoShape = false, leansOnHeld = 0, fleeingWorks = walkingWorks = true, passes.clear(), pushed.clear();
    stars = starsNeed = refuseObjects = policeKnow = police = starsBefore = 0, starsAllowed = 5;
    makePoliceList(), makeDeeds(), makeFit();
    starsForbidden = searchGoesOn = starsOff = false, tellsJumps = true;
    chaseEnded = crimesForgotten = policeCleared = false;
    broken.clear(), typed.clear();
    guestStart = guestEnd = 0;
    reenters = true, freesAfter = 0;
    newHud();
    map = std::make_unique<Movie>("MovieView \"memory:$8041e300000,314637,0:str:00048\"", 40);
}

// The old one stays in memory: that the game makes a new HUD at the very place of the old one is not known from anybody,
// and nothing could tell the two apart.
void World::newHud() {
    static std::vector<std::unique_ptr<Movie>> old;
    if (hud) old.push_back(std::move(hud));
    hud = std::make_unique<Movie>("MovieView \"memory:$8041e300000,824569,0:str:00048\"", 25);
}

// ---- the world
static bool isRamp(uint64_t model) { return model == 0x4fa5457540944a1a || model == 0x450344a2bc79a5e2 || model == 0xa31879ed14ab7034; }
bool World::rampAt(V at, float& height, Handle& which) const {
    if (rampsHaveNoShape) return false;
    for (const Handle h : all(4)) {
        const Extra& e = extras.at(h);
        if (!isRamp(modelOf(h)) || !e.hasCollision || (e.attachedTo.low && !e.isSolidWhenAttached)) continue;
        const uint8_t* const t = memory(h);
        const V p = place(h), r = get<V>(t, 0x40), fw = get<V>(t, 0x50), u = get<V>(t, 0x60);
        if (u.z < 0.3f) continue; // of a looping, nobody can stand there
        const float dx = at.x - p.x, dy = at.y - p.y, x = dx * r.x + dy * r.y, flat = std::hypot(fw.x, fw.y), far = (dx * fw.x + dy * fw.y) / flat;
        // Straight above the point, also when the ramp itself is tilted.
        const float y = (far + 0.9f * fw.z) / (flat + (rampsAreTurned ? 0.36f : -0.36f) * fw.z);
        if (std::abs(x) > 1.5f || std::abs(y) > 2.5f) continue;
        const float part = (y + 2.5f) / 5;
        height = p.z + y * fw.z + 1.8f * (rampsAreTurned ? 1 - part : part) * u.z, which = h;
        return true;
    }
    return false;
}
Handle World::make(int kind, uint64_t model, V at, float heading, int origin) {
    for (auto s = static_cast<uint32_t>(firstSlot[kind]); s < static_cast<uint32_t>(slotsEach[kind]); s++) {
        if (tags[kind][s]) continue;
        uint8_t* const t = items[kind] + s * entitySize;
        std::memset(t, 0, entitySize);
        const uint32_t id = s | static_cast<uint32_t>(kind) << 17 | (++turnOf[kind][s] & 0x3ffu) << 22;
        uint8_t* const shape = shapes[kind][s].bytes;
        std::memset(shape, 0, sizeof(Shape));
        put(shape, 0x60, model), put(shape, 0x264, 0xf6a70676u);
        const V low = kind == 2 ? V{-0.95f, -2.2f, -0.6f} : kind == 3 ? V{-0.3f, -0.3f, -1} : V{-1.5f, -2.5f, 0}, high = kind == 2 ? V{0.95f, 2.3f, 0.8f} : kind == 3 ? V{0.3f, 0.3f, 0.9f} : V{1.5f, 2.5f, isRamp(model) ? 1.8f : 0.9f};
        put(shape, 0x30, low), put(shape, 0x40, high);
        put(t, 0x20, shape), t[0x30] = static_cast<uint8_t>(kind), t[0x34] = 1, put(t, 0x9c, id), put(t, 0xe8, static_cast<uint32_t>(origin) << 18 | (kind == 3 && origin != 7 ? 4u : 0u) | (kind == 3 && origin == 7 ? 4u : 0u));
        tags[kind][s] = 0x1ffff;
        Handle h;
        thingHandle(t, &h, 0);
        extras[h] = {};
        setPlace(h, at), setAngles(h, {0, 0, heading});
        return h;
    }
    broken.push_back("the world is full");
    return {};
}
uint8_t* World::memory(Handle h) const {
    if (!h.low) return nullptr;
    const auto kind = static_cast<uint32_t>((h.low - 0x100000000ull) & 0xffffffff);
    for (uint32_t k = 2; k < 5; k++) {
        const uint32_t id = kind - 0x10000 * k, slot = id & 0x1ffff;
        if ((id >> 17 & 31) == k && slot < static_cast<uint32_t>(slotsEach[k]) && tags[k][slot] && get<uint32_t>(items[k] + slot * entitySize, 0x9c) == id) return items[k] + slot * entitySize;
    }
    return nullptr;
}
void World::destroy(Handle h) {
    uint8_t* const t = memory(h);
    if (!t) return broken.push_back("something was deleted twice");
    tags[t[0x30]][get<uint32_t>(t, 0x9c) & 0x1ffff] = 0;
    for (auto& [who, e] : extras) if (e.attachedTo == h) e.attachedTo = {};
    extras.erase(h);
}
V World::place(Handle h) const {
    const uint8_t* const t = memory(h);
    if (!t) return {};
    return {get<float>(t, 0x70) + 32.0f * get<int16_t>(t, 0x7c), get<float>(t, 0x74) + 32.0f * get<int16_t>(t, 0x7e), get<float>(t, 0x78)};
}
void World::setPlace(Handle h, V at) {
    uint8_t* const t = memory(h);
    if (!t) return;
    const auto cx = static_cast<int16_t>(std::floor(at.x / 32)), cy = static_cast<int16_t>(std::floor(at.y / 32));
    put(t, 0x70, at.x - 32.0f * cx), put(t, 0x74, at.y - 32.0f * cy), put(t, 0x78, at.z), put(t, 0x7c, cx), put(t, 0x7e, cy);
}
void World::setAngles(Handle h, V a) {
    uint8_t* const t = memory(h);
    if (!t) return;
    extras[h].angles = a;
    const float sp = std::sin(a.x), cp = std::cos(a.x), sr = std::sin(a.y), cr = std::cos(a.y), sh = std::sin(a.z), ch = std::cos(a.z);
    const V f1 = {-sh * cp, ch * cp, sp}, r0 = {ch, sh, 0}, u0 = {sh * sp, -ch * sp, cp};
    const V r = {r0.x * cr - u0.x * sr, r0.y * cr - u0.y * sr, r0.z * cr - u0.z * sr}, u = {u0.x * cr + r0.x * sr, u0.y * cr + r0.y * sr, u0.z * cr + r0.z * sr};
    put(t, 0x40, r), put(t, 0x50, f1), put(t, 0x60, u);
}
int World::count(int kind) const { return static_cast<int>(std::count_if(tags[kind], tags[kind] + slotsEach[kind], [](uint32_t v) { return v != 0; })); }
std::vector<Handle> World::all(int kind) const {
    std::vector<Handle> out;
    for (int s = 0; s < slotsEach[kind]; s++)
        if (tags[kind][s]) thingHandle(items[kind] + s * entitySize, &out.emplace_back(), 0);
    return out;
}
uint64_t World::modelOf(Handle h) const { const uint8_t* const t = memory(h); return t ? get<uint64_t>(get<const uint8_t*>(t, 0x20), 0x60) : 0; }
uint32_t World::idOf(Handle h) const { const uint8_t* const t = memory(h); return t ? get<uint32_t>(t, 0x9c) : 0; }
// The slot of a piece, from our own list: one of each kind. What is not in it, such as a head, has a slot of the body.
uint32_t World::slotOfPiece(uint32_t id) {
    static const auto all = [] {
        const auto joaat = [](const std::string& t) { uint32_t n = 0; for (const char c : t) n += static_cast<uint8_t>(c), n += n << 10, n ^= n >> 6; n += n << 3, n ^= n >> 11; return n + (n << 15); };
        std::map<uint32_t, uint32_t> m = {{0xb0d1, joaat("heads")}, {0xb0d2, joaat("bodyshape")}};
        const std::map<std::string, std::string> slots = {{"Hats and caps", "hats"}, {"Helmets", "helmets"}, {"T-shirts and tops", "tshirts"}, {"Shirts", "shirts"}, {"Jackets and coats", "jackets"}, {"Trousers", "pants"}, {"Shorts", "shorts"},
                                                         {"Shoes", "shoes"}, {"Dresses and jumpsuits", "dress"}, {"Hairstyles", "hair"}, {"Hair colour", "haircolor"}};
        std::ifstream f("data/pieces.tsv");
        std::string line;
        for (std::getline(f, line); std::getline(f, line);) {
            std::vector<std::string> part(1);
            for (const char c : line) if (c == '\t') part.emplace_back(); else part.back() += c;
            const auto s = slots.find(part[3]);
            const uint32_t key = static_cast<uint32_t>(std::stoul(part[0], nullptr, 16));
            // Tattoos go on five places. One hat is not known to this version.
            m[key] = part[3] == "Tattoos" ? joaat("tattoo" + std::to_string(key % 5)) : part[1] == "Bucket Hat" ? 0 : joaat(s == slots.end() ? part[3] : s->second);
        }
        return m;
    }();
    const auto i = all.find(id);
    return i == all.end() ? 0 : i->second;
}

void World::sit(Handle person, Handle car) {
    if (const Handle before = extras[person].car; before.low && memory(before)) extras[before].driver = {};
    extras[person].car = car;
    if (car.low) extras[car].driver = person, setPlace(person, place(car));
}

// A vehicle on its tail tips over. It stops at the next one when that is held in its place, and pushes it when it is not.
void World::fall(Handle h, V& a, float dt) {
    Extra& e = extras.at(h);
    const float ch = std::cos(a.z), sh = std::sin(a.z);
    float spin = e.spin.x * ch + e.spin.y * sh - 3.1f * std::cos(a.x) * dt;
    V at = place(h);
    const float was = a.x - (e.spin.x * ch + e.spin.y * sh) * dt, tail = 2.2f; // it turns around the edge of its tail
    const float moved = tail * (std::cos(a.x) - std::cos(was));
    at.x += -sh * moved, at.y += ch * moved, at.z = floorAt(at) + tail * std::sin(a.x) + 0.6f * std::cos(a.x);
    setPlace(h, at), e.velocity = {};
    const float nose = 2.3f * std::cos(a.x) + 0.6f * std::sin(a.x);
    for (const Handle o : all(2)) {
        Extra& next = extras.at(o);
        const V p = place(o);
        const float far = (p.x - at.x) * -sh + (p.y - at.y) * ch, side = (p.x - at.x) * ch + (p.y - at.y) * sh;
        if (o == h || next.angles.x < 1.2f || far < 0.5f || far > 5 || std::abs(side) > 1.9f || nose < far - 0.4f) continue;
        if (next.isFrozen) a.x -= spin * dt, spin = 0, leansOnHeld++;
        else if (next.spin.x * ch + next.spin.y * sh > spin * 0.6f) next.spin = {ch * spin * 0.6f, sh * spin * 0.6f, 0};
    }
    if (a.x <= 0.05f) a.x = 0, spin = 0, e.velocity = {}, e.stood = false;
    e.spin = {ch * spin, sh * spin, 0};
}

void World::physics(float dt) {
    for (auto& p : pending)
        if (p.frame <= frameCount) { const Handle h = make(p.kind, p.model, p.at, p.heading, p.kind == 2 ? 5 : 7); extras[h].looks = p.looks; }
    std::erase_if(pending, [&](const auto& p) { return p.frame <= frameCount; });
    for (int k = 2; k < 5; k++)
        for (const Handle h : all(k)) {
            Extra& e = extras[h];
            if (e.attachedTo.low) {
                const V at = place(e.attachedTo);
                const float a = extras[e.attachedTo].angles.z;
                setPlace(h, {at.x + std::cos(a) * e.offset.x - std::sin(a) * e.offset.y, at.y + std::sin(a) * e.offset.x + std::cos(a) * e.offset.y, at.z + e.offset.z});
                setAngles(h, {e.turned.x, e.turned.y, a + e.turned.z});
                continue;
            }
            if (e.isFrozen) { e.stood = k == 2 && e.angles.x > 1.2f; continue; }
            V at = place(h);
            // A jump: 0.7 s in which the animation alone says how fast it goes up and down.
            if (h == player && !e.car.low) {
                const bool wants = (seenByGame & jumpButton) && !(wasSeen & jumpButton);
                if (wants && e.jumpLeft <= 0 && at.z < floorAt(at) + 1.05f) e.jumpLeft = 0.7f;
                if (e.jumpLeft > 0) e.jumpLeft -= dt, e.velocity.z = e.jumpLeft > 0.35f ? 3.4f : e.jumpLeft > 0 ? -3.4f : e.velocity.z;
            }
            const float feet = k == 3 ? 1 : k == 2 ? 0.6f : 0, floor = floorAt(at) + feet;
            if (at.z > floor + 0.02f) e.velocity.z -= 9.81f * dt;
            at.x += e.velocity.x * dt, at.y += e.velocity.y * dt, at.z += e.velocity.z * dt;
            // A vehicle that meets a ramp rolls up on it. One that sleeps does not.
            float up;
            Handle which;
            if (k == 2 && e.isAwake && rampAt(at, up, which) && !passes.contains({which, h}) && at.z < up + 0.6f && at.z > up - 1.5f) {
                const Handle carrier = extras[which].attachedTo;
                const V v = carrier.low ? extras[carrier].velocity : extras[which].velocity;
                float further = up;
                (void)rampAt({at.x, at.y + 0.05f, at.z}, further, which);
                at.z = up + 0.6f, e.velocity.z = std::max(e.velocity.z, (e.velocity.y - v.y) * (further - up) / 0.05f), e.velocity.y += (v.y - e.velocity.y) * 0.02f;
            }
            if (at.z <= floor) at.z = floor, e.velocity.z = std::max(e.velocity.z, 0.0f), e.velocity.x *= 1 - 0.2f * dt, e.velocity.y *= 1 - 0.2f * dt;
            if (k == 3 && e.follows.low && memory(e.follows)) {
                const V to = place(e.follows);
                e.goal = {to.x + e.offset.x, to.y + e.offset.y, to.z};
            }
            if (k == 3 && e.entering.low && memory(e.entering)) e.goal = place(e.entering), e.pace = 2;
            if (k == 3 && enterWorks && e.entering.low && memory(e.entering) && !e.pullsOut && std::hypot(e.goal.x - at.x, e.goal.y - at.y) < 2.5f) {
                if ((e.climbs += dt) < 1) continue;
                e.climbs = 0;
                extras[e.entering].guests[e.seat] = h, e.car = e.entering, e.entering = {}, e.pace = 0;
                continue;
            }
            if (k == 3 && e.pace > 0) {
                const float dx = e.goal.x - at.x, dy = e.goal.y - at.y, far = std::sqrt(dx * dx + dy * dy);
                if (far > std::max(0.3f, e.follows.low && !e.offset.y && !e.offset.x ? e.nearEnough : 0)) at.x += dx / far * e.pace * 1.6f * dt, at.y += dy / far * e.pace * 1.6f * dt;
            }
            // Somebody else at the wheel.
            if (k == 2 && e.driver.low && !(e.driver == player) && e.pace > 0) {
                if (e.follows.low && memory(e.follows)) { const V to = place(e.follows); e.goal = {to.x + e.offset.x, to.y + e.offset.y, to.z}; }
                const float dx = e.goal.x - at.x, dy = e.goal.y - at.y, far = std::sqrt(dx * dx + dy * dy), step = std::min(e.pace * dt, far);
                e.driven = far > 0.5f ? V{dx / far * step / dt, dy / far * step / dt, 0} : V{};
                if (far > 0.5f) at.x += dx / far * step, at.y += dy / far * step;
            }
            setPlace(h, at);
            if (e.spin.x || e.spin.y || e.spin.z) {
                V a = e.angles;
                const float ch = std::cos(a.z), sh = std::sin(a.z);
                const V fwd = get<V>(memory(h), 0x50);
                a.x += (e.spin.x * ch + e.spin.y * sh) * dt, a.z += e.spin.z * dt;
                if (!e.stood) a.y += (e.spin.x * fwd.x + e.spin.y * fwd.y) * dt;
                if (e.stood) fall(h, a, dt);
                setAngles(h, a);
            }
            if (k == 2 && e.driver.low && memory(e.driver)) setPlace(e.driver, at);
            if (k == 2 && enterWorks)
                for (const Handle& g : e.guests)
                    if (g.low && memory(g)) setPlace(g, at);
        }
}

void World::scripts() {
    using P = void (*)(Call*);
    alignas(16) uint64_t out[4] = {};
    Call call = {nullptr, out, 0};
#ifdef SIM_NATIVE
    (void)sizeof(P), playerWhole(&call);
#else
    reinterpret_cast<P>(live(Fact::PlayerHandle))(&call);
#endif
    if (isPlaying && !(Handle{out[0], out[1]} == player)) broken.push_back("player: another result");
    using F = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    if (reinterpret_cast<F>(routineAt(Fact::ScriptSlot))(0xabc0, 2, 3, 4, 5, 6) != scriptResult) broken.push_back("script: another result");
}

void World::renders() {
    for (const uint64_t holder : {hud->at(), map->at(), hud->at()})
        if (reinterpret_cast<RenderFn>(routineAt(Fact::RenderSlot))(holder) != renderResult) broken.push_back("render: another result");
}

uint32_t World::readPad(int handle, uint32_t held) {
    alignas(16) uint8_t sample[128];
    buttons = held;
    using F = int (*)(int, uint8_t*);
    if (reinterpret_cast<F>(routineAt(Fact::PadSlot))(handle, sample) != 0) broken.push_back("pad: another result");
    uint32_t seen;
    std::memcpy(&seen, sample, 4);
    if (!(seen & 0x80000000)) broken.push_back("pad: the system's bit is gone");
    if ((held & 0x100) && !(seen & 0x100) && sample[8] == 255) broken.push_back("pad: L2 is hidden but still pulled");
    if (handle == 1) std::memcpy(seenStick, sample + 4, 6);
    return seen & 0x7fffffff;
}

void World::flee(int style, float speed) {
    const auto put = [](uint8_t* to, size_t place, auto v) { std::memcpy(to + place, &v, sizeof v); };
    static constexpr uint32_t kinds[] = {0x1e2, 0x1d2, 0x1ce, 0x203};
    put(fleeMind, 0x78, fleeTree), put(fleeTree, 0x10, 1u), put(fleeTree, 0x28, fleeTask[0]);
    for (int i = 0; i < 4; i++) {
        put(fleeTask[i], 0xd0, 0x140000u | kinds[i]), put(fleeTask[i], 0x68, i < 3), put(fleeTask[i], 0x20, i < 3 ? fleeTask[i + 1] : nullptr);
        put(fleeTask[i], 0x140, i ? 0x40389204 : style), put(fleeTask[i], 0x1d4, speed);
    }
    put(fleeTask[0], 0x248, 4), mind = fleeMind, fleeing = 1;
}
int World::fleeStyle(int which) const { int v; return std::memcpy(&v, fleeTask[which] + 0x140, 4), v; }
float World::fleeSpeed(int which) const { float v; return std::memcpy(&v, fleeTask[which] + 0x1d4, 4), v; }
void World::fleeFrame() {
    if (!fleeing) return void(mind = mind == fleeMind ? nullptr : mind);
    const int style = fleeStyle(1) | 0x40000000, next = style | 0x40000;
    std::memcpy(fleeTask[2] + 0x140, &style, 4), std::memcpy(fleeTask[3] + 0x140, &next, 4), std::memcpy(fleeTask[2] + 0x1d4, fleeTask[1] + 0x1d4, 4);
}
// The camera as the game keeps it: ahead, up, and a place that counts from the middle of a square of 32 m. Here it is where the player is.
void World::turnCamera(V ahead) {
    V* const at = &var<V>(Fact::CameraAhead);
    const float flat = std::hypot(ahead.x, ahead.y);
    eye = place(player);
    const int16_t square[2] = {static_cast<int16_t>(std::lround(eye.x / 32)), static_cast<int16_t>(std::lround(eye.y / 32))};
    at[0] = ahead, at[1] = {-ahead.x / flat * ahead.z, -ahead.y / flat * ahead.z, flat, 0}, at[2] = {eye.x - 32.0f * square[0], eye.y - 32.0f * square[1], eye.z, 0};
    std::memcpy(&at[2].w, square, sizeof square);
}
void World::frame() {
    fleeFrame();
    auto& flip = var<uint32_t>(Fact::FrameFlip);
    flip ^= 1;
    var<uint32_t>(Fact::FrameShown) = flip ^ 1;
    put(&var<uint8_t>(Fact::Sprites) + flip * 0x7d08, 0x7d00, 0u);
    spritePlaces.clear();
    frameCount++;
    const uint32_t held = buttons;
    wasSeen = seenByGame, seenByGame = readPad(1, held);
    readPad(2, 0);
    buttons = held;
    if (policeKnow > 0 && stars > 0 && (hasPoliceList() ? searchStars() < 6 && policeCome(searchStars()) : stars < 6) && --policeKnow >= 0 && frameCount % 60 == 0) police++;
    if (stars == 0) police = 0;
    searchFrame();
    if (!isPaused) {
        physics(0.016f * gameSpeed);
        for (int i = 0; i < playersPerFrame; i++) scripts();
        if (*threadSlot) broken.push_back("somebody still stands in for a script");
        if (locks != 0) broken.push_back("the lock is still held");
    }
    if (!typed.empty() && var<int32_t>(Fact::KeyboardState) == 0) {
        std::memcpy(&var<char>(Fact::KeyboardText), typed.c_str(), typed.size() + 1);
        var<int32_t>(Fact::KeyboardState) = 1, typed.clear();
    }
    renders();
}

// ---- looking at the screen
namespace {

struct Seen {
    std::string chosen; // the name of the row that is lit, in the panel
    size_t figures = 0;
    std::vector<std::string> texts;
    std::string svg;
};

std::string part(const std::string& s, const std::string& from, const std::string& to) {
    const size_t a = s.find(from);
    const size_t b = a == std::string::npos ? a : s.find(to, a + from.size());
    return b == std::string::npos ? "" : s.substr(a + from.size(), b - a - from.size());
}

void walk(const Object& o, Seen& seen) {
    if (!o.isVisible()) return;
    char line[400];
    if (o.pen) {
        if (!o.pen->defs.empty()) seen.svg += "<defs>" + o.pen->defs + "</defs>\n";
        for (const auto& g : o.pen->figures) {
            seen.figures++;
            snprintf(line, sizeof line, "' fill='%s' fill-opacity='%g' fill-rule='evenodd'/>\n", g.fill.c_str(), g.alpha);
            seen.svg += "<path d='" + g.path + line;
        }
    }
    if (const auto html = o.texts.find("htmlText"); html != o.texts.end()) {
        const std::string all = part(html->second, "\">", "</font>"), text = all.substr(all.rfind("\">") + 2), side = part(html->second, "align=\"", "\""), face = part(html->second, "$font", "\"");
        const double x = o.numbers.at("x"), wide = o.numbers.at("width"), size = atof(part(html->second, "size=\"", "\"").c_str());
        seen.texts.push_back(text);
        if (seen.chosen.empty() && part(html->second, "color=\"", "\"") == "#12121A") seen.chosen = text;
        snprintf(line, sizeof line, "<text x='%g' y='%g' font-size='%g' class='f%s' fill='%s' fill-opacity='%g' text-anchor='%s'>", side == "left" ? x : side == "right" ? x + wide : x + wide / 2,
                 o.numbers.at("y") + size * 0.98, size, face.c_str(), part(html->second, "color=\"", "\"").c_str(), o.numbers.at("alpha"), side == "left" ? "start" : side == "right" ? "end" : "middle");
        seen.svg += line + text + "</text>\n";
    }
    for (const Object* child : o.children) walk(*child, seen);
}

Seen look(const Movie& hud) {
    Seen seen;
    walk(hud.root, seen);
    return seen;
}

}

std::string World::svg(const std::string& back) const {
    std::string out = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 3840 2160' width='1920' height='1080'>" + back + look(*hud).svg;
    char line[300];
    for (const auto& s : spritePlaces) {
        const double x = s[0] * 3840, y = s[1] * 2160, wd = s[2] * 3840, ht = s[3] * 2160;
        snprintf(line, sizeof line, "<use href='#car' x='%g' y='%g' width='%g' height='%g'/>\n", x - wd / 2, y - ht / 2, wd, ht);
        out += line;
    }
    return out + "</svg>";
}
std::vector<std::string> World::shownTexts() const { return look(*hud).texts; }
std::string World::chosenRow() const { return look(*hud).chosen; }
size_t World::shownFigures() const { return look(*hud).figures; }

// ---- the console
SimConsole* SimConsole::current;
namespace {
int gameOpen(const char* name, int flags, int mode) {
    if (reinterpret_cast<uint64_t>(__builtin_frame_address(0)) % 16) broken("the stack was not straight");
    return SimConsole::current->named && flags == 2 && mode == 0 && std::string(name) == "/sim" ? 9 : -1;
}
uint64_t gameMap(uint64_t at, uint64_t size, int protection, int flags, int file, uint64_t offset) {
    if (protection != 3 || flags != 0x91 || file != 9 || offset) return broken("mmap: wrong arguments"), ~0ull;
    return SimConsole::current->openForGame(at, size) ? at : ~0ull - 16;
}
int gameClose(int file) { return file == 9 ? 0 : -1; }
}

SimConsole::SimConsole() { current = this, world().threadSlot = &threadSlot; }
SimConsole::~SimConsole() {
#ifdef SIM_NATIVE
    games_ = mine_ = 0;
#endif
    if (games_) mach_vm_deallocate(mach_task_self(), games_, size_);
    if (mine_) mach_vm_deallocate(mach_task_self(), mine_, size_);
}

bool SimConsole::step() {
    if (operations++ != faultAt_) return true;
    if (fault_ == Fault::GameDies) die();
    return fault_ != Fault::Refuse;
}

std::optional<chancla::Running> SimConsole::findGame() {
    if (!step() || !isStarted || isDead) return std::nullopt;
    return chancla::Running{World::pid, title};
}
bool SimConsole::isAlive(int pid) {
    step();
    return isStarted && !isDead && pid == World::pid;
}
uint64_t SimConsole::base(int) { return step() && !isDead ? World::base : 0; }

std::vector<chancla::Range> SimConsole::map(int) {
    if (!step() || isDead) return {};
    const uint64_t code = World::base + codeSize, constants = code + 0x800000, end = World::base + world().version.codeSize + World::dataSize;
    std::vector<chancla::Range> all = {{constants, end, 3}, {0x10000, 0x20000, 3}, {World::base, World::base + 0x100000, 5}, {World::base + 0x100000, code, 5}, {code, constants, 1}};
    // What is really in our own process there, so that the free place is free here too.
    mach_vm_address_t at = 0x10000000;
    for (;;) {
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t name;
        if (mach_vm_region(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO_64, reinterpret_cast<vm_region_info_t>(&info), &n, &name) != KERN_SUCCESS || at > 0x100000000) break;
        if (at != games_ && (at + size <= World::base || at >= end)) all.push_back({at, at + size, 1});
        at += size;
    }
#ifdef SIM_NATIVE
    for (const chancla::Range& r : roomRanges())
        if (r.start != games_) all.push_back(r);
#endif
    if (games_ && codeOnly_) all.push_back({games_, games_ + codeOnly_, 5}), all.push_back({games_ + codeOnly_, games_ + size_, 3});
    else if (games_) all.push_back({games_, games_ + size_, protection_});
    return all;
}

// A game that is closing reads as zeros, and says that all went well.
bool SimConsole::read(int, uint64_t from, void* to, size_t size) {
    if (!step()) return false;
    const uint64_t end = World::base + world().version.codeSize + World::dataSize;
    const bool isGame = from >= World::base && from + size <= end;
    if (isDead || (isHidden && from < World::base + codeSize)) return std::memset(to, 0, size), true;
    mach_vm_size_t got = 0;
    if (isGame) std::memcpy(to, reinterpret_cast<void*>(World::real(from)), size);
    else if (const uint64_t ours = realOurs(from, size); ours && ours != from) std::memcpy(to, reinterpret_cast<void*>(ours), size);
    else return mach_vm_read_overwrite(mach_task_self(), from, size, reinterpret_cast<mach_vm_address_t>(to), &got) == KERN_SUCCESS && got == size;
    return true;
}

bool SimConsole::write(int, uint64_t to, uint64_t value) {
    writes++;
    if (isDead) writesWhenDead++;
    if (!step() || isDead) return false;
    if (isHidden && (!toldHidden || to < World::base + codeSize)) broken("hidden code: written the way that takes the console down");
    const uint64_t ours = realOurs(to, 8);
    __atomic_store_n(reinterpret_cast<uint64_t*>(ours ? ours : World::real(to)), value, __ATOMIC_SEQ_CST);
    return true;
}
bool SimConsole::writeCode(int, uint64_t to, const void* from, size_t size) {
    writes++;
    if (isDead) writesWhenDead++;
    if (isHidden) broken("hidden code: somebody wanted to change it");
    if (to % 0x1000 + size > 0x1000) world().broken.push_back("code across two pages");
    if (!step() || isDead || !codeWritable) return false;
    // For tools/run_bytes.py, which has another look at them.
    if (size > 64 && static_cast<const uint8_t*>(from)[0]) if (FILE* f = fopen("build/way-in.bin", "wb")) fwrite(&to, 8, 1, f), fwrite(from, 1, size, f), fclose(f);
    std::memcpy(reinterpret_cast<void*>(World::real(to)), from, size);
    return true;
}
uint64_t SimConsole::systemFunction(int, const char* name) {
    if (!step() || isDead) return 0;
    const std::string n = name;
#ifdef SIM_NATIVE
    return n == "shm_open" ? 0x880000100 : n == "mmap" ? 0x880000200 : n == "close" ? 0x880000300 : 0;
#endif
    return n == "shm_open" ? reinterpret_cast<uint64_t>(gameOpen) : n == "mmap" ? reinterpret_cast<uint64_t>(gameMap) : n == "close" ? reinterpret_cast<uint64_t>(gameClose) : 0;
}

bool SimConsole::openForGame(uint64_t place, size_t size) {
    if (!gameMaps || games_ || size != size_) return false;
#ifdef SIM_NATIVE
    games_ = place;
    world().guestStart = 0x10000, world().guestEnd = ~0ull;
    roomIsAt(reinterpret_cast<uint8_t*>(mine_), place, chancla::Image(*guestFile));
    return true;
#endif
    vm_prot_t now_, most;
    mach_vm_address_t there = place;
    if (mach_vm_remap(mach_task_self(), &there, size_, 0, VM_FLAGS_FIXED, mach_task_self(), mine_, 0, &now_, &most, VM_INHERIT_SHARE) != KERN_SUCCESS) return false;
    games_ = there;
    world().guestStart = there, world().guestEnd = there + size_;
    return true;
}

chancla::Answer SimConsole::remote(int, chancla::Remote call, const uint64_t (&a)[6]) {
    if (!step() || !kstuff) return {false, 78};
    if (isDead) return {false, 3};
    switch (call) {
    case chancla::Remote::GetPid: return {true, World::pid};
    case chancla::Remote::Close: return {true, 0};
    case chancla::Remote::OpenShared: return named && std::string(reinterpret_cast<const char*>(a[0])) == "/sim" ? chancla::Answer{true, 9} : chancla::Answer{false, 2};
    case chancla::Remote::Map: {
        const bool before = gameMaps;
        gameMaps = true;
        const bool isGood = a[2] == 3 && a[3] == 0x91 && a[4] == 9 && openForGame(a[0], a[1]);
        gameMaps = before;
        return isGood ? chancla::Answer{true, a[0]} : chancla::Answer{false, 12};
    }
    default: return {false, 78};
    }
}

chancla::Shared SimConsole::share(size_t size) {
    mach_vm_address_t here = 0;
#ifdef SIM_NATIVE
    if (!step()) return {};
    mine_ = reinterpret_cast<uint64_t>(newRoom(size)), size_ = size, named = true;
    return {reinterpret_cast<uint8_t*>(mine_), "/sim"};
#endif
    if (!step() || mach_vm_map(mach_task_self(), &here, size, 0x3fff, VM_FLAGS_ANYWHERE, 0, 0, false, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE, VM_PROT_ALL, VM_INHERIT_SHARE) != KERN_SUCCESS) return {};
    mine_ = here, size_ = size, named = true;
    return {reinterpret_cast<uint8_t*>(here), "/sim"};
}

bool SimConsole::allowRunning(int, uint64_t start, size_t size) {
    if (!step() || isDead || !runAllowed || start != games_ || size != size_) return false;
    protection_ = 7;
#ifdef SIM_NATIVE
    return true;
#endif
    return mprotect(reinterpret_cast<void*>(start), size, PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}

bool SimConsole::allowRunningOnly(int, uint64_t start, size_t code) {
    if (!step() || isDead || !runAllowed || !kstuff || start != games_ || code >= size_ || code % 0x4000) return false;
    codeOnly_ = code;
#ifdef SIM_NATIVE
    return true;
#endif
    return mprotect(reinterpret_cast<void*>(start), code, PROT_READ | PROT_EXEC) == 0;
}

// What a system function does when the bytes of the loader call it.
uint64_t SimConsole::systemCall(uint64_t function, const char* name, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    switch (function) {
    case 0x880000100: return static_cast<uint64_t>(static_cast<int64_t>(named && std::string(name) == "/sim" && b == 2 && c == 0 ? 9 : -1));
    case 0x880000200:
        if (c != 3 || d != 0x91 || e != 9 || f) broken("mmap: wrong arguments");
        return openForGame(a, b) ? a : ~0ull - 16;
    case 0x880000300: if (a != 9) broken("close: another file"); return 0;
    default: return broken("way in: a call of something else"), 0;
    }
}
void SimConsole::tell(uint64_t place, uint64_t value) {
    if (const uint64_t ours = realOurs(place, 8)) std::memcpy(reinterpret_cast<void*>(ours), &value, 8);
    else broken("way in: writes somewhere else");
}
uint64_t SimConsole::realOurs(uint64_t place, size_t size) const {
#ifdef SIM_NATIVE
    return roomBehind(place, size);
#endif
    return (void)size, place >= World::base && place < World::base + 0x10000000 ? 0 : place;
}
const std::vector<uint8_t>* SimConsole::guestFile;

size_t SimConsole::readSaved(void* to, size_t size) {
    if (!disk || disk->empty()) return 0;
    std::memcpy(to, disk->data(), std::min(size, disk->size()));
    return std::min(size, disk->size());
}
bool SimConsole::writeSaved(const void* from, size_t size) {
    if (!disk) return true;
    disk->assign(static_cast<const uint8_t*>(from), static_cast<const uint8_t*>(from) + size);
    return true;
}

std::vector<uint8_t> SimConsole::readFile(const char* name, size_t most) {
    const auto file = files.find(name);
    if (file == files.end()) return {};
    return {file->second.begin(), file->second.begin() + static_cast<long>(std::min(most, file->second.size()))};
}
bool SimConsole::writeFile(const char* name, const void* from, size_t size) {
    if (diskIsFull) return false;
    files[name].assign(static_cast<const uint8_t*>(from), static_cast<const uint8_t*>(from) + size);
    return true;
}
void SimConsole::startFetching(const chancla::Wanted& what) {
    wanted.push_back(what), busyUntil = now + internetTakes;
    underway = internet ? internet(what) : chancla::Fetched{chancla::Trouble::NoNetwork, "nobody answers", {}};
}
void SimConsole::startGiving(std::vector<uint8_t> file) {
    busyUntil = now + 300;
    underway = loader ? loader(file) : chancla::Fetched{chancla::Trouble::NoLoader, "nobody takes it", {}};
}
void SimConsole::startStoring(const chancla::Source& from, const std::string& version, std::vector<uint8_t> file) {
    busyUntil = now + 500;
    underway = store ? store(from, version, file) : chancla::Fetched{chancla::Trouble::NotStored, "nothing to replace"};
}
std::optional<chancla::Fetched> SimConsole::fetched() {
    if (!underway || now < busyUntil) return std::nullopt;
    auto answer = std::move(underway);
    underway.reset();
    return answer;
}

void SimConsole::sleep(int ms) {
    if (now > 3 * 3600 * 1000) printf("FAIL  no end after three hours\n"), exit(1);
    for (int left = ms; left > 0; left -= 16) {
        now += static_cast<uint64_t>(std::min(left, 16));
        while (!events_.empty() && events_.begin()->first <= now) {
            const auto what = std::move(events_.begin()->second);
            events_.erase(events_.begin());
            for (const auto& each : what) each();
        }
        if (isStarted && !isDead && runsFrames) world().frame();
    }
}

bool SimConsole::logHas(const std::string& text) const { return std::ranges::any_of(lines, [&](const auto& l) { return l.find(text) != std::string::npos; }); }
bool SimConsole::noticeHas(const std::string& text) const { return std::ranges::any_of(notices, [&](const auto& l) { return l.find(text) != std::string::npos; }); }

}
