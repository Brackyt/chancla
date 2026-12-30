// Enemies that come for the player: one squad, or wave after wave.
#include "cast.h"
#include "make.h"
#include "menu.h"
#include "player.h"
#include "toys.h"
#include "world.h"

namespace chancla {

int world::squadKind, world::squadSize = 4;
constexpr const char* const world::squadNames[] = {"Gang", "Cartel", "Soldiers", "SWAT"};

namespace {

using namespace world;
using toys::isRecord, toys::bestWave;

constexpr uint64_t looks[][2] = {{0x724abb11bf7f968f, 0xbd770653856867a6}, {0x052c28dd4e645be0, 0xe530e201d561e896}, {0x3fdca8bfd9f800ae, 0x4a7b7af98f05be42}, {0xe30935864a8fdb5a, 0xf3de794c9bfd8990}};
constexpr uint32_t guns[][2] = {{0x362c337e, 0x78f78bad}, {0x78f78bad, 0xf238661c}, {0x298d4e30, 0xd1882243}, {0x298d4e30, 0xf238661c}};
constexpr int most_ = 20;

struct Enemy {
    Handle who;
    int mark;
    uint32_t gun;
    cast::Duel duel;
    uint64_t downAt; // 0: still up
};
constinit Enemy enemies[most_] = {};
int count, wave; // 0: no game
int coming;
uint64_t nextWaveAt, turnAt;

void came(Handle h, int kind) {
    coming = most(0, coming - 1);
    if (!h) return;
    if (count == most_) return remove(h);
    keep(h);
    constexpr int neverFlees = 5, alsoUnarmed = 46;
    native(Fact::CalmPerson, h, true), native(Fact::KeepTask, h, true);
    native(Fact::CombatAttribute, h, neverFlees, true), native(Fact::CombatAttribute, h, alsoUnarmed, true);
    const uint32_t me = native<uint32_t>(Fact::Side, powers::now().player), foes = cast::sideOf(cast::foe);
    cast::hate(foes, me), cast::hate(me, foes), native(Fact::SideSet, h, foes, 0);
    native(Fact::CombatAbility, h, 1), native(Fact::CombatRange, h, 1), native(Fact::CombatMovement, h, 2), native(Fact::Accuracy, h, least(20 + wave * 3, 60));
    const uint32_t gun = guns[kind][static_cast<int>(chance() * 1.99f)];
    player::armSoon(h, gun);
    enemies[count++] = {h, markOf(h, joaat("blip_style_enemy")), gun, {}, 0};
}

// Around the player, out of sight if that goes, on firm ground.
bool send(const Now& n, int kind, int many) {
    int sent = 0;
    for (int i = 0; i < many; i++) {
        const float angle = 2 * pi * (static_cast<float>(i) + chance() * 0.6f) / static_cast<float>(many), far = 28 + chance() * 16;
        Vec to = n.place + Vec{cosine(angle) * far, sine(angle) * far, 0};
        float ground, water;
        if (!surfaceBelow(to + Vec{0, 0, 12}, ground) || size(ground - n.place.z) > 14 || waterAt(Vec{to.x, to.y, ground}, water)) to = n.place + ahead(n.heading) * -20, ground = n.place.z - 1;
        to.z = ground;
        if (!maker::add({.kind = Kind::Person, .model = looks[kind][i % 2], .place = to, .heading = headingOf(n.place - to), .tag = kind, .done = came})) break;
        sent++;
    }
    coming += sent;
    return sent > 0;
}

void drop(int i) {
    unmark(enemies[i].mark);
    if (exists(enemies[i].who)) remove(enemies[i].who);
    enemies[i] = enemies[--count];
}

int standing() {
    int n = 0;
    for (int i = 0; i < count; i++) n += enemies[i].downAt == 0;
    return n;
}

void over() {
    const auto done = static_cast<float>(wave - 1);
    const bool hasBegun = wave > 0;
    wave = 0, nextWaveAt = 0;
    if (!hasBegun) return;
    if (isRecord(bestWave, done) && done > 0) celebrate("New record", done, " waves");
    else celebrate("Survived", done, " waves");
    for (int i = 0; i < count; i++) enemies[i].downAt = 1; // they leave
}
void game(const Now& n) {
    if (n.isDead) return over();
    if (n.inMission || n.inScene) return over();
    const int left = standing() + coming;
    char text[24];
    Text(text) << wave;
    if (wave) showScore("Wave", text, true);
    if (left) return nextWaveAt = n.ms + 5000, showScore("Left", static_cast<float>(left), "");
    if (n.ms < nextWaveAt) return showScore("Next wave", static_cast<float>(nextWaveAt - n.ms) / 1000, " s");
    // Whoever made it gets their breath back.
    const int full = native<int>(Fact::MostHealth, n.player);
    if (full > 0) native(Fact::SetHealth, n.player, full, Handle(), 0, 0);
    wave++;
    send(n, least((wave - 1) / 3, 3), least(1 + wave * 2, 14));
    nextWaveAt = n.ms + 5000;
}

void frame(const Now& n) {
    for (int i = 0; i < count; i++) {
        Enemy& e = enemies[i];
        const bool isThere = exists(e.who);
        if (!isThere || (e.downAt && n.ms - e.downAt > 9000)) {
            drop(i--);
            continue;
        }
        if (!e.downAt && native<bool>(Fact::IsDead, e.who, true)) e.downAt = n.ms, unmark(e.mark), e.mark = 0;
        if (!e.downAt) cast::watch(n, e.duel, e.who);
    }
    if (n.ms > turnAt) {
        turnAt = n.ms + 250;
        static int turn_;
        for (int k = 0; k < 4 && count; k++) {
            turn_ = (turn_ + 1) % count;
            Enemy& e = enemies[turn_];
            if (e.downAt || n.isDead) continue;
            const float far = (placeOf(e.who) - n.place).size();
            if (far > 160) { // the player ran away: they are not that easy to lose
                float ground;
                Vec to = n.place - ahead(n.heading) * 35;
                if (surfaceBelow(to + Vec{0, 0, 12}, ground)) to.z = ground + 1, setPlace(e.who, to), e.duel = {};
            }
            if (e.gun && !native<bool>(Fact::WeaponHas, e.who, e.gun, 0, 0)) { // the weapon first
                if (!e.duel.since) e.duel.since = n.ms;
                if (n.ms - e.duel.since < 5000) continue;
                e.gun = 0, e.duel = {};
            }
            if (!e.duel.toldAt) cast::engage(n, e.duel, e.who, n.player);
            else cast::fightOn(n, e.duel, e.who, n.player, e.gun, 8);
        }
    }
    if (wave || nextWaveAt) {
        if (wave || n.ms >= nextWaveAt) game(n);
        else showScore("First wave", static_cast<float>(nextWaveAt - n.ms) / 1000, " s");
    }
}

bool stop() {
    maker::cancel(came), coming = 0;
    wave = 0, nextWaveAt = 0;
    for (int left = 4; count && left > 0; left--) drop(count - 1);
    return count == 0;
}

}

const Power wavesPower = {"Enemies", [] { return count > 0 || coming > 0 || wave > 0 || nextWaveAt > 0; }, frame, stop};

void world::callSquad() { say(squadNames[squadKind], send(powers::now(), squadKind, squadSize) ? "coming for you" : maker::lastProblem()); }
void world::endSquad() {
    if (!count && !coming && !wave && !nextWaveAt) return say("Enemies", "nobody is here");
    maker::cancel(came), coming = 0, wave = 0, nextWaveAt = 0;
    while (count) drop(count - 1);
    say("Enemies", "gone");
}
void world::survival() {
    if (wave || nextWaveAt) return endSquad();
    if (powers::now().inMission) return say("Survival", "not during a mission");
    nextWaveAt = nowMs() + 5000;
    say("Survival", "take a weapon");
}
void world::tellSurvival(int, Text& out) { wave || nextWaveAt ? out << "running" : out << "start"; }

}
