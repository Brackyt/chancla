// Moving like nobody can: high jumps, jumps from the air, running fast, landing like a hammer.
//
// While somebody jumps, the animation decides how fast they move: a speed that is set from outside is gone in the next
// frame. So these carry the player, a bit in each frame, and leave the falling to the game. Two menus that work on this
// version do it that way.
#include "menu.h"
#include "parts.h"
#include "player.h"

namespace chancla {

int player::jump, player::run = 100, player::noFallDamage, player::airJumps, player::slam, player::swim = 100;

namespace {

using namespace player;

constexpr float standing = 1.0f; // the middle of the body above the ground

// Is there room? Then a bit further.
bool carry(const Now& n, const Vec& step) {
    const Vec from = placeOf(n.player), way = step.unit();
    const float body = way.z > 0.5f ? 1.0f : way.z < -0.5f ? 0.9f : 0.5f;
    Vec hit;
    if (lineHits(from, from + step + way * body, 0x13, n.player, hit)) return false;
    setPlace(n.player, from + step);
    return true;
}

// Goes up as far as it was told, slower and slower, as a thrown ball does.
class Rise {
public:
    void start(const Now& n, float height, const char* name) {
        speed_ = root(2 * gravity * height), wanted_ = height, name_ = name;
        from_ = top_ = placeOf(n.player).z, since_ = n.ms;
    }
    bool isOn() const { return speed_ > 0; }
    void end() { speed_ = 0; }

    void frame(const Now& n) {
        if (speed_ <= 0) return;
        const float step = speed_ * n.gameSeconds;
        const bool isBlocked = !carry(n, {0, 0, step});
        // Nor may the game pull down in the meantime.
        setVelocity(n.player, {n.velocity.x, n.velocity.y, speed_});
        speed_ -= gravity * n.gameSeconds;
        top_ = most(top_, placeOf(n.player).z);
        if (isBlocked) return void(speed_ = 0);
        if (speed_ > 0 && n.ms - since_ < 6000) return;
        speed_ = 0;
        const float gone = placeOf(n.player).z - from_;
        if (gone < wanted_ * 0.4f) problem("J2", name_, "the game holds you down");
        else report("moves: went up, in tenths of a metre: ", "", static_cast<int64_t>(gone * 10));
    }

private:
    float speed_ = 0, wanted_ = 0, from_ = 0, top_ = 0;
    const char* name_ = "";
    uint64_t since_ = 0;
};
constinit Rise rise = {};

Handle wearer;
bool wasFlag, wasJumping, isDiving;
uint32_t before, jumpButton = button::cross; // Square with the game's Classic buttons
uint64_t pressedAt;
int airLeft, silentJumps;
float highest;

bool isOn() { return isFlying() || jump || run != 100 || swim != 100 || noFallDamage || airJumps || slam || rise.isOn(); }

void flag(Handle who, bool on) { native(Fact::PersonFlag, who, 1049, on); }

void slamDown(const Now& n) {
    constexpr float reach = 14;
    static Near around[14];
    const int count = nearest(Kind::Car, n.place, reach, around, size(around), [](Thing) { return true; });
    for (int i = 0; i < count; i++) {
        const Handle h = handleOf(around[i].thing);
        const Vec away = (around[i].place - n.place).unit();
        const float strong = (1 - around[i].distance / reach) * clamp(highest, 5, 25);
        native(Fact::Wake, h);
        setVelocity(h, velocityOf(h) + Vec{away.x * strong, away.y * strong, strong * 0.55f});
    }
    native(Fact::Explode, n.place - Vec{0, 0, 0.9f}, 12, 0, 0.02f, false, true, 0.6f); // a push that harms nobody
    native(Fact::CamShake, joaat("hand_shake"), 1.4f);
    celebrate("Ground slam", highest, " m");
}

void runFast(const Now& n, bool isSwimming) {
    const int factor = isSwimming ? swim : run;
    if (factor == 100 || n.velocity.flat() < (isSwimming ? 0.5f : 2.5f)) return;
    carry(n, Vec{n.velocity.x, n.velocity.y, isSwimming ? n.velocity.z : 0} * ((static_cast<float>(factor) / 100 - 1) * n.gameSeconds));
}

void inTheAir(const Now& n, uint32_t fresh, float height) {
    highest = most(highest, height);
    if (airJumps && (fresh & jumpButton) && n.ms - pressedAt > 200) {
        if (airLeft > 0) airLeft--, isDiving = false, pressedAt = n.ms, rise.start(n, static_cast<float>(jump ? jump : 3), "Jump in the air");
    }
    if (slam && (fresh & button::circle) && height > 1.8f) isDiving = true, rise.end();
    if (!isDiving) return;
    constexpr float fast = 34;
    const float step = least(fast * n.gameSeconds, height - standing);
    if (step > 0) carry(n, {0, 0, -step});
    setVelocity(n.player, {0, 0, -fast});
}

void landed(const Now& n) {
    if (isDiving) slamDown(n);
    isDiving = false, airLeft = airJumps, highest = 0;
}

void frame(const Now& n) {
    if (wearer && wearer != n.player && exists(wearer)) flag(wearer, false);
    if (wearer != n.player) wasFlag = false;
    wearer = n.player;
    const bool wantsFlag = isFlying() || noFallDamage || jump || airJumps || slam;
    if (wantsFlag != wasFlag) flag(n.player, wantsFlag), wasFlag = wantsFlag;
    // What the menu keeps for itself is no jump.
    const uint32_t held = pad::held() & ~pad::kept(), fresh = held & ~before;
    before = held;
    if (n.car || n.isDead || isFlying()) return rise.end(), void(isDiving = false);
    const float height = native<float>(Fact::HeightAbove, n.player, false);
    const bool isJumping = native<bool>(Fact::IsJumping, n.player), isSwimming = native<bool>(Fact::IsSwimming, n.player);
    const bool isUp = isJumping || rise.isOn() || height > standing + 0.35f;

    if (height < standing + 0.35f && (fresh & (button::cross | button::square))) jumpButton = fresh & button::cross ? button::cross : button::square, pressedAt = n.ms;
    // The game says when a jump begins. Should it not, then the button and the feet that leave the ground do.
    const bool isSilent = !isJumping && pressedAt && n.ms - pressedAt < 500 && height > standing + 0.35f && !wasJumping;
    if (((isJumping && !wasJumping) || (isSilent && !rise.isOn())) && !isSwimming && height < standing + 1.4f) {
        if (isSilent && ++silentJumps == 3) report("moves: the game does not tell of jumps, going by the button");
        airLeft = airJumps, highest = height;
        if (jump) rise.start(n, static_cast<float>(jump), "Super jump");
        if (!isSilent && n.ms - pressedAt > 600) pressedAt = n.ms;
        wasJumping = true;
    }
    if (isJumping || !isUp) wasJumping = isJumping;

    rise.frame(n);
    if (isUp && !isSwimming) inTheAir(n, fresh, height);
    if (isDiving && height < standing + 0.45f) landed(n);
    else if (!isUp) landed(n);
    if (!isUp || isSwimming) runFast(n, isSwimming);
}

bool stop() {
    jump = noFallDamage = airJumps = slam = 0, run = swim = 100;
    rise.end(), isDiving = false;
    if (wearer && wasFlag && exists(wearer)) flag(wearer, false);
    wasFlag = false, wearer = {};
    return true;
}

}

const Power movesPower = {"Moves", isOn, frame, stop};

void player::leap() {
    const Now& n = powers::now();
    if (n.car || n.isDead) return say("Leap", "on foot only");
    rise.start(n, static_cast<float>(jump ? jump : 6), "Leap");
}

}
