#include "cast.h"
#include "menu.h"
#include "player.h"

namespace chancla {

int player::godMode, player::endlessFocus, player::onBike, player::stamina, player::lungs, player::standing, player::unseen, player::ignoredByAll, player::drunk,
    player::clean;

namespace {

using namespace player;

// Being invincible does not cover every kind of damage. Proofs and the scale of each kind do the rest.
class Shield {
public:
    void frame(Handle me, uint64_t now) {
        if (wearer_ && (!godMode || wearer_ != me)) take();
        if (!godMode || (wearer_ && now < again_)) return;
        if (!wearer_) {
            wearer_ = me;
            proofs_ = native<int>(Fact::GetProofs, me);
            report("god mode: on");
        }
        put(true, 0xff);
        again_ = now + 250; // the game forgets it now and then
    }

    void take() {
        if (!wearer_) return;
        if (exists(wearer_)) put(false, proofs_);
        wearer_ = {};
        report("god mode: off, as it was before");
    }
    bool isWorn() const { return static_cast<bool>(wearer_); }

private:
    void put(bool on, int proofs) const {
        native(Fact::SetInvincible, wearer_, on);
        native(Fact::SetProofs, wearer_, proofs, false);
        native(Fact::StaySeated, wearer_, on ? 1 : 0);
        static constexpr int kinds[] = {1, 2, 4, 7, 8, 10, 11, 12, 17};
        for (const int kind : kinds) native(Fact::DamageScale, wearer_, kind, on ? 0.0f : 1.0f);
    }

    Handle wearer_;
    int proofs_ = 0;
    uint64_t again_ = 0;
};

constinit Shield shield = {};

// Everything else that stays on the body. Each line: what it is, how it starts, how it ends.
Handle body;
struct Was { bool stamina, lungs, standing, unseen, ignored, drunk, focus, bike; } was;
uint64_t bodyAgain;
uint64_t vestUntil; // a vest is on its way, and is filled when it is on

// Of the two abilities only one has a bar. The other has nothing to fill, and the game may have made it endless itself: hands off.
bool isBarHeld[2];

void holdFocus(Handle b) {
    static int falls;
    for (int i = 0; i < 2; i++) {
        const float before = native<float>(Fact::FocusAmount, b, i);
        native(Fact::FocusMeter, b, i, 1.0f);
        const float full = native<float>(Fact::FocusAmount, b, i);
        if (!(full > 0)) continue;
        if (!isBarHeld[i] || (before < full * 0.99f && falls++ < 5)) {
            char room[60];
            Text t(room);
            t << i << (isBarHeld[i] ? ", fell to " : ", had ");
            t.tenths(before) << " of ";
            t.tenths(full);
            report("endless focus: ", t.c_str());
        }
        native(Fact::FocusEndless, b, i, true); // the game's own: nothing is taken off the bar
        isBarHeld[i] = true;
    }
}

void letFocusGo(Handle b) {
    for (int i = 0; i < 2; i++)
        if (isBarHeld[i]) native(Fact::FocusEndless, b, i, false), isBarHeld[i] = false;
}

void undo(Handle b) {
    if (!exists(b)) return void((was = {}, isBarHeld[0] = isBarHeld[1] = false));
    if (was.stamina) native(Fact::PersonFlag, b, 540, false);
    if (was.lungs) native(Fact::Breath, b, -1.0f), native(Fact::PersonFlag, b, 211, true);
    if (was.standing) native(Fact::MayFall, b, true), native(Fact::FallCauses, b, 0);
    if (was.unseen) native(Fact::AlphaEnd, b), native(Fact::Visible, b, true);
    if (was.ignored) native(Fact::Ignored, b, false);
    if (was.drunk) native(Fact::Drunk, b, false, 0.0f);
    if (was.focus) letFocusGo(b);
    if (was.bike && !godMode) native(Fact::StaySeated, b, 0);
    was = {};
}

bool fillPlates(Handle who) {
    bool hasPlates = false;
    for (int plate = 0; plate < 6; plate++) {
        const float full = native<float>(Fact::PlateMost, who, plate);
        if (full > 0) native(Fact::PlateSet, who, full, plate), hasPlates = true;
    }
    return hasPlates;
}

void waitForVest(const Now& n) {
    if (fillPlates(n.player)) return vestUntil = 0, report("armour: vest put on and filled"), say("Armour", "vest on, and full");
    if (n.ms > vestUntil) vestUntil = 0, report("armour: no plates after the vest was put on"), say("Armour", "the vest did not bring any plates");
}

bool bodyIsOn() { return vestUntil || endlessFocus || onBike || stamina || lungs || standing || unseen || ignoredByAll || drunk || clean; }

void bodyFrame(const Now& n) {
    const Was want = {stamina != 0, lungs != 0, standing != 0, unseen != 0, ignoredByAll != 0, drunk != 0, endlessFocus != 0, onBike != 0};
    const bool isLess = (was.stamina && !want.stamina) || (was.lungs && !want.lungs) || (was.standing && !want.standing) || (was.unseen && !want.unseen) ||
                        (was.ignored && !want.ignored) || (was.drunk && !want.drunk) || (was.focus && !want.focus) || (was.bike && !want.bike);
    if (body && (body != n.player || isLess)) undo(body), bodyAgain = 0;
    body = n.player;
    if (vestUntil) waitForVest(n);
    if (ignoredByAll) native(Fact::NoAlarmNow), native(Fact::NoAngerNow);
    if (n.ms < bodyAgain) return;
    bodyAgain = n.ms + 400;
    if (endlessFocus) holdFocus(body);
    if (onBike) native(Fact::StaySeated, body, 1);
    if (stamina) native(Fact::PersonFlag, body, 540, true);
    if (lungs) native(Fact::Breath, body, 100000.0f), native(Fact::PersonFlag, body, 211, false);
    if (standing) native(Fact::MayFall, body, false), native(Fact::FallCauses, body, 0x7ff);
    if (unseen) native(Fact::Alpha, body, unseen == 1 ? 60 : 0, false);
    if (ignoredByAll) native(Fact::Ignored, body, true);
    if (drunk && !was.drunk) native(Fact::Drunk, body, true, 1.0f);
    if (clean) native(Fact::BloodOff, body), native(Fact::MarksOff, body, 17, 0), native(Fact::DirtOff, body), native(Fact::WetOff, body);
    was = want;
}

}

const Power shieldPower = {"God mode", [] { return godMode || shield.isWorn(); }, [](const Now& n) { shield.frame(n.player, n.ms); }, [] { return godMode = 0, shield.take(), true; }};
const Power bodyPower = {"Body", bodyIsOn, bodyFrame, [] {
                             vestUntil = 0;
                             endlessFocus = onBike = stamina = lungs = standing = unseen = ignoredByAll = drunk = clean = 0;
                             if (body) undo(body);
                             return true;
                         }};

void player::heal() {
    const Handle me = powers::now().player;
    const int full = native<int>(Fact::MostHealth, me);
    if (full <= 0) return problem("H1", "Health", "the game does not say how much is full");
    native(Fact::SetHealth, me, full, Handle(), 0, 0);
    native(Fact::Stamina, me, 1.0f);
    native(Fact::FocusMeter, me, 0, 1.0f), native(Fact::FocusMeter, me, 1, 1.0f);
    say("Health", "full");
}

// The focus runs out when the menu comes in. Why is not known. So for a while it is filled and held, and the log gets what an
// answer needs: how much there was, whether the game counts it as in use, during what it fell, and how it goes on afterwards.
void player::guardFocus(const Now& n, const char* during) {
    static uint64_t from;
    static float keep[2];
    static int falls, looked;
    static constexpr int looks[] = {0, 3000, 19000, 25000, 60000}; // ms: two while it is held, then on its own
    constexpr uint64_t held = 20000;
    if (!have<Fact::FocusAmount, Fact::FocusMeter>() || looked == size(looks)) return;
    const bool isFirst = !from;
    if (isFirst) from = n.ms;
    const bool isHeld = n.ms - from <= held, isLook = n.ms - from >= static_cast<uint64_t>(looks[looked]);
    if (!isHeld && !isLook) return;
    float now[2];
    for (int i = 0; i < 2; i++) now[i] = native<float>(Fact::FocusAmount, n.player, i);
    const bool isLess = isHeld && !isFirst && (now[0] < keep[0] * 0.99f || now[1] < keep[1] * 0.99f);
    if (isLook || (isLess && falls < 8)) {
        char room[100];
        Text t(room);
        t.tenths(now[0]) << " and ";
        t.tenths(now[1]);
        for (int i = 0; have<Fact::FocusActive, Fact::FocusEnabled>() && i < 2; i++) {
            if (native<bool>(Fact::FocusActive, n.player, i)) t << ", " << i << " in use";
            if (!native<bool>(Fact::FocusEnabled, n.player, i)) t << ", " << i << " switched off";
        }
        if (isLess) falls++, t << ", less than before. During: " << during;
        report("focus ", t.c_str());
        if (isLook) looked++;
    }
    for (int i = 0; isHeld && i < 2; i++) {
        if (isFirst || now[i] < keep[i] * 0.99f) native(Fact::FocusMeter, n.player, i, 1.0f), keep[i] = native<float>(Fact::FocusAmount, n.player, i);
        else keep[i] = most(keep[i], now[i]);
    }
}

// Without a vest there is nothing to fill: so one is put on first, and filled as soon as it is there.
void player::armour() {
    if (fillPlates(powers::now().player)) return say("Armour", "full");
    if (cast::wearVest()) vestUntil = powers::now().ms + 8000;
}

void player::wash() {
    const Handle me = powers::now().player;
    native(Fact::BloodOff, me), native(Fact::MarksOff, me, 17, 0), native(Fact::DirtOff, me), native(Fact::WetOff, me);
    say("Clean", "blood, dirt and water off");
}

}
