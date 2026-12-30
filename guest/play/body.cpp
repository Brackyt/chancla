#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

int player::godMode, player::godFair = 1, player::stamina, player::lungs, player::standing, player::unseen, player::ignoredByAll, player::drunk,
    player::clean;

namespace {

using namespace player;

// Being invincible does not cover every kind of damage. Proofs and the scale of each kind do the rest.
class Shield {
public:
    void frame(const Now& n) {
        const Handle me = n.player;
        const uint64_t now = n.ms;
        if (wearer_ && (!godMode || wearer_ != me)) take();
        if (!godMode) return;
        const bool lets = isAttacked(n);
        if (lets != lets_) lets_ = lets, again_ = 0, report(lets ? "god mode: they may shoot and hit" : "god mode: whole again");
        if (lets_ && wearer_ && !n.isDead) refill(me);
        if (wearer_ && now < again_) return;
        if (!wearer_) {
            wearer_ = me;
            proofs_ = native<int>(Fact::GetProofs, me);
            report("god mode: on");
        }
        put(true, lets_ ? proofs_ : 0xff);
        again_ = now + 250; // the game forgets it now and then
    }

    void take() {
        if (!wearer_) return;
        if (exists(wearer_)) put(false, proofs_);
        wearer_ = {}, lets_ = false, foes_ = 0, foughtAt_ = 0;
        report("god mode: off, as it was before");
    }
    bool isWorn() const { return static_cast<bool>(wearer_); }

private:
    // Some do not shoot at who cannot be hurt, they only aim. So while somebody fights the player, nearly nothing of each hit gets
    // through instead of nothing at all, and that is made good in the same frame.
    bool isAttacked(const Now& n) {
        if (!godFair || !known(Fact::InCombat)) return false;
        for (int i = 0; i < foes_ && !isShotAt_; i++)
            if (exists(foe_[i]) && native<bool>(Fact::IsShooting, foe_[i])) isShotAt_ = true, report("god mode: somebody shot, after ms ", "", static_cast<int64_t>(n.ms - since_));
        if (n.ms >= look_) {
            look_ = n.ms + 400, foes_ = 0;
            static Near near[14];
            const int found = nearest(Kind::Person, n.place, 70, near, size(near), [&](Thing t) { return t != n.body; });
            for (int i = 0; i < found && foes_ < size(foe_); i++)
                if (const Handle h = handleOf(near[i].thing); h && native<bool>(Fact::InCombat, h, n.player)) foe_[foes_++] = h;
            if (foes_ || world::zombies) {
                if (!lets_) since_ = n.ms, isShotAt_ = false;
                foughtAt_ = n.ms;
            }
        }
        return foughtAt_ && n.ms - foughtAt_ < 6000;
    }
    static void refill(Handle me) {
        const int full = native<int>(Fact::MostHealth, me);
        if (full > 0 && native<int>(Fact::Health, me) < full) native(Fact::SetHealth, me, full, Handle(), 0, 0);
    }
    void put(bool on, int proofs) const {
        native(Fact::SetInvincible, wearer_, on && !lets_);
        native(Fact::SetProofs, wearer_, proofs, false);
        native(Fact::StaySeated, wearer_, on ? 1 : 0);
        static constexpr int kinds[] = {1, 2, 4, 7, 8, 10, 11, 12, 17};
        for (const int kind : kinds) native(Fact::DamageScale, wearer_, kind, !on ? 1.0f : lets_ ? 0.02f : 0.0f);
    }

    Handle wearer_;
    Handle foe_[4] = {};
    int proofs_ = 0, foes_ = 0;
    uint64_t again_ = 0, look_ = 0, foughtAt_ = 0, since_ = 0;
    bool lets_ = false, isShotAt_ = false;
};

constinit Shield shield = {};

// Everything else that stays on the body. Each line: what it is, how it starts, how it ends.
Handle body;
struct Was { bool stamina, lungs, standing, unseen, ignored, drunk; } was;
uint64_t bodyAgain;

void undo(Handle b) {
    if (!exists(b)) return void(was = {});
    if (was.stamina) native(Fact::PersonFlag, b, 540, false);
    if (was.lungs) native(Fact::Breath, b, -1.0f), native(Fact::PersonFlag, b, 211, true);
    if (was.standing) native(Fact::MayFall, b, true), native(Fact::FallCauses, b, 0);
    if (was.unseen) native(Fact::AlphaEnd, b), native(Fact::Visible, b, true);
    if (was.ignored) native(Fact::Ignored, b, false);
    if (was.drunk) native(Fact::Drunk, b, false, 0.0f);
    was = {};
}

bool bodyIsOn() { return stamina || lungs || standing || unseen || ignoredByAll || drunk || clean; }

void bodyFrame(const Now& n) {
    const Was want = {stamina != 0, lungs != 0, standing != 0, unseen != 0, ignoredByAll != 0, drunk != 0};
    const bool isLess = (was.stamina && !want.stamina) || (was.lungs && !want.lungs) || (was.standing && !want.standing) || (was.unseen && !want.unseen) ||
                        (was.ignored && !want.ignored) || (was.drunk && !want.drunk);
    if (body && (body != n.player || isLess)) undo(body), bodyAgain = 0;
    body = n.player;
    if (ignoredByAll) native(Fact::NoAlarmNow), native(Fact::NoAngerNow);
    if (n.ms < bodyAgain) return;
    bodyAgain = n.ms + 400;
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

const Power shieldPower = {"God mode", [] { return godMode || shield.isWorn(); }, [](const Now& n) { shield.frame(n); }, [] { return godMode = 0, shield.take(), true; }};
const Power bodyPower = {"Body", bodyIsOn, bodyFrame, [] {
                             stamina = lungs = standing = unseen = ignoredByAll = drunk = clean = 0;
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

void player::armour() {
    const Handle me = powers::now().player;
    bool hasVest = false;
    for (int plate = 0; plate < 6; plate++) {
        const float full = native<float>(Fact::PlateMost, me, plate);
        if (full > 0) native(Fact::PlateSet, me, full, plate), hasVest = true;
    }
    say("Armour", hasVest ? "full" : "put on a vest first");
}

void player::wash() {
    const Handle me = powers::now().player;
    native(Fact::BloodOff, me), native(Fact::MarksOff, me, 17, 0), native(Fact::DirtOff, me), native(Fact::WetOff, me);
    say("Clean", "blood, dirt and water off");
}

}
