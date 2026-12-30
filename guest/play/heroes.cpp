// Hero sets: many switches at once, for one kind of hero. The next one, or the same again, puts back what was there before.
#include "menu.h"
#include "player.h"
#include "toys.h"

namespace chancla {

namespace {

using namespace player;

struct Piece { int* number; int to; };
struct Hero { Piece piece[10]; };
constexpr Hero heroes[] = {
    // The flying one
    {{{&godMode, 1}, {&flight, 1}, {&flightSpeed, 60}, {&punch, 60}, {&noFallDamage, 1}, {&standing, 1}, {&jump, 10}}},
    // The fast one
    {{{&run, 1200}, {&swim, 400}, {&stamina, 1}, {&jump, 8}, {&standing, 1}, {&noFallDamage, 1}, {&wallRun, 1}}},
    // The wall climber
    {{{&wallRun, 1}, {&jump, 14}, {&airJumps, 2}, {&noFallDamage, 1}, {&glide, 1}, {&run, 300}, {&stamina, 1}}},
    // The brute: large, slow, and everything flies away
    {{{&toys::sizeMe, 180}, {&godMode, 1}, {&punch, 80}, {&slam, 1}, {&jump, 24}, {&standing, 1}, {&noFallDamage, 1}}},
    // The ghost
    {{{&unseen, 1}, {&ignoredByAll, 1}, {&godMode, 1}, {&stamina, 1}, {&run, 200}, {&noFallDamage, 1}}},
    // The rocket man
    {{{&jetpack, 1}, {&glide, 1}, {&heat, 1}, {&godMode, 1}, {&noFallDamage, 1}}},
    // The flea
    {{{&toys::sizeMe, 40}, {&jump, 30}, {&airJumps, 5}, {&run, 500}, {&noFallDamage, 1}, {&stamina, 1}}},
};
constexpr const char* names[] = {"The flying one", "The fast one", "The wall climber", "The brute", "The ghost", "The rocket man", "The flea"};
static_assert(size(names) == size(heroes));

int worn = -1;
int before[size(heroes[0].piece)];

void takeOff() {
    if (worn < 0) return;
    const Hero& h = heroes[worn];
    for (int i = 0; i < size(h.piece); i++)
        if (h.piece[i].number && *h.piece[i].number == h.piece[i].to) *h.piece[i].number = before[i]; // what was changed since stays
    worn = -1;
}

}

// The switches themselves belong to other powers, which put them out on their own.
const Power heroSetsPower = {"Hero sets", [] { return false; }, [](const Now&) {}, [] { return worn = -1, true; }};

void player::beHero(int which) {
    const int was = worn;
    takeOff();
    if (was == which) return say(names[which], "off");
    const Hero& h = heroes[which];
    for (int i = 0; i < size(h.piece); i++)
        if (h.piece[i].number) before[i] = *h.piece[i].number, *h.piece[i].number = h.piece[i].to;
    worn = which;
    say(names[which], "on");
}
void player::tellHero(int which, Text& out) { out << (worn == which ? "On" : "Off"); }

}
