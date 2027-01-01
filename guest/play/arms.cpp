#include "aim.h"
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "make.h"
#include "parts.h"
#include "player.h"
#include "toys.h"

namespace chancla {

int player::endlessAmmo, player::noReload, player::rounds, player::noRecoil, player::noSpread, player::rapid, player::force, player::homing, player::trigger, player::special;
constexpr const char* const player::homingNames[] = {"Off", "Near the middle", "Anywhere in sight"};
constexpr const char* const player::triggerNames[] = {"Off", "Who attacks me", "Everybody"};
constexpr const char* const player::specialNames[] = {"Nothing more", "Take me there", "Throw a car", "Kill at once", "Delete", "Lift it up"};
constexpr const char* const player::rapidNames[] = {"Off", "Twice as fast", "Three times", "Five times"};
constexpr const char* const player::roundNames[] = {"Normal", "Explosive", "Fire", "Fireworks", "Lightning", "Water", "Foam", "Paint"};

namespace {

using namespace player;

// Gives one weapon after another. The game takes some frames for each.
class Gift {
public:
    void add(uint32_t id, bool hold) {
        if (count_ < size(waiting_)) waiting_[count_++] = {id, hold};
    }
    bool isBusy() const { return count_ > 0 || current_.id; }
    void cancel() { count_ = 0, current_ = {}; }
    int left() const { return count_; }

    void frame(const Now& n) {
        const uint64_t age = n.ms - since_;
        if (!current_.id) {
            if (count_ == 0) return;
            current_ = waiting_[0];
            for (int i = 1; i < count_; i++) waiting_[i - 1] = waiting_[i];
            count_--, since_ = n.ms, asked_ = false;
        } else if (native<bool>(Fact::WeaponHas, n.player, current_.id, 0, 0)) {
            if (asked_ && age < 250) return;
            if (current_.hold) equip(n.player, current_.id);
            current_ = {};
        } else if (!asked_) {
            asked_ = true;
            giveTo(n.body, current_.id);
        } else if (age > 4000) {
            const int row = weapons.find(current_.id);
            problem("G1", row < 0 ? "Weapon" : weapons.name(row), "the game did not give it");
            current_ = {};
        }
    }

private:
    struct One { uint32_t id; bool hold; };
    One waiting_[120] = {}, current_ = {};
    int count_ = 0;
    uint64_t since_ = 0;
    bool asked_ = false;
};
constinit Gift gift = {};

// Weapons for others than our own people: enemies, and people in a riot.
struct Armed { Handle who; uint32_t weapon; uint64_t since; };
constinit Armed waitingFor[32] = {};
int waitingCount;
void armOthers(const Now& n) {
    constexpr int atOnce = 6;
    for (int i = 0; i < waitingCount && i < atOnce; i++) {
        Armed& a = waitingFor[i];
        bool isDone = !exists(a.who) || native<bool>(Fact::IsDead, a.who, true);
        if (!isDone && native<bool>(Fact::WeaponHas, a.who, a.weapon, 0, 0)) equip(a.who, a.weapon), native(Fact::AmmoEndless, a.who, true), isDone = true;
        else if (!isDone && !a.since) a.since = n.ms, giveTo(thingOf(a.who), a.weapon);
        else if (!isDone && n.ms - a.since > 1500) report("a weapon was not taken"), isDone = true;
        if (!isDone) continue;
        for (int k = i + 1; k < waitingCount; k++) waitingFor[k - 1] = waitingFor[k];
        waitingCount--, i--;
    }
}

Handle holder;
uint64_t again, shotAt, triggerAt;
bool isPushing, isSteering;
constinit Made<12> thrown = {};
bool wasEndless, wasFull;
uint8_t recoil;
bool hasRecoil;


// Where the player aims, and what is there.
bool aimedAt(const Now& n, float far, Vec& where, Handle& what) {
    const Vec eye = native<Vec>(Fact::CameraPlace), look = {at<float>(live(Fact::CameraAhead)), at<float>(live(Fact::CameraAhead) + 4), at<float>(live(Fact::CameraAhead) + 8)};
    const float length = look.size();
    if (length < 0.9f || length > 1.1f) return false;
    const Vec from = eye + look * 0.5f, to = eye + look * far;
    if (!lineHits(from, to, 0x1f, n.player, where, &what)) where = to, what = {};
    return true;
}

uint32_t inHand(Handle who) {
    constexpr uint32_t bareHands = 0xa2719263, emptyHands = 0x5595784f;
    alignas(16) static uint32_t weapon[4];
    weapon[0] = 0;
    native<bool>(Fact::WeaponHeld, who, &weapon[0], 0, 0);
    return weapon[0] == bareHands || weapon[0] == emptyHands ? 0 : weapon[0];
}

// Where the bullets go. Both are numbers of a kind of weapon, so whoever holds the same one gets them too, and the old ones come back.
//   spread: how far a bullet strays, and how much wider that gets with each shot
//   recoil: boxes with a lowest and a highest push, one of which is drawn for each shot
//   rate:   the least time from one shot to the next. Each shot reads it anew (what comes 0x10 behind it is only for barrels that spin)
class Steady {
public:
    void frame(const Now& n) {
        if (rapid != rapid_) giveBack(true, true, false), rapid_ = rapid;
        if (!noSpread || !noRecoil) giveBack(noSpread != 0, noRecoil != 0, true);
        if ((!noSpread && !noRecoil && !rapid) || n.ms < next_) return;
        next_ = n.ms + 150;
        const uint32_t weapon = inHand(n.player);
        if (!weapon) return;
        if (noSpread && known(Fact::WeaponSheet))
            if (const uint64_t sheet = sheetOf(weapon, spreadSheet)) still(sheet + 0x20, 1, weapon), still(sheet + 0x4c, 1, weapon);
        constexpr float parts[] = {1, 1 / 2.0f, 1 / 3.0f, 1 / 5.0f};
        if (rapid && known(Fact::WeaponSheet))
            if (const uint64_t sheet = sheetOf(weapon, rateSheet)) still(sheet + 0x160, 1, weapon, parts[rapid]);
        if (noRecoil && have<Fact::PersonPart, Fact::HeldItem, Fact::RecoilBox>() && !n.car) boxes(n);
    }
    void giveBack(bool keepsSpread = false, bool keepsRecoil = false, bool keepsRate = false) {
        for (int i = 0; i < count_; i++) {
            const Kept& k = kept_[i];
            if (!k.weapon ? keepsRecoil : k.isRate ? keepsRate : keepsSpread) continue;
            // Only where the same thing still is.
            const bool isThere = k.weapon ? sheetOf(k.weapon, k.isRate ? rateSheet : spreadSheet) == k.sheet : at<uint64_t>(k.place - 0x10) == live(Fact::RecoilBox);
            for (int v = 0; isThere && v < k.count; v++) putAt(k.place + 4ull * v, k.was[v]);
            kept_[i--] = kept_[--count_];
        }
    }
    bool isOn() const { return count_ > 0; }

private:
    struct Kept {
        uint64_t place, sheet;
        uint32_t weapon; // 0: a box
        int count;
        bool isRate;
        float was[8];
    };
    static constexpr uint32_t spreadSheet = 0x60, rateSheet = 0x10; // of what there is about a weapon
    static uint64_t sheetOf(uint32_t weapon, uint32_t which) {
        const Calling calling(Fact::WeaponSheet);
        const uint64_t what = routine<uint64_t(uint32_t)>(Fact::WeaponSheet)(weapon), about = isPointer(what) ? at<uint64_t>(what + 0x28) : 0, sheet = isPointer(about) ? at<uint64_t>(about + which) : 0;
        return isPointer(sheet) ? sheet : 0;
    }
    // part: how much is left of each number.
    void still(uint64_t place, int count, uint32_t weapon = 0, float part = 0) {
        for (int i = 0; i < count_; i++)
            if (kept_[i].place == place) return;
        if (count_ == size(kept_)) return;
        const bool isRate = part > 0;
        Kept k = {place, weapon ? sheetOf(weapon, isRate ? rateSheet : spreadSheet) : 0, weapon, count, isRate, {}};
        for (int i = 0; i < count; i++) {
            k.was[i] = at<float>(place + 4ull * i);
            if (!(k.was[i] > -1000 && k.was[i] < 1000) || (isRate && !(k.was[i] > 0.005f && k.was[i] < 20))) return; // that is something else
        }
        kept_[count_++] = k;
        for (int i = 0; i < count; i++) putAt(place + 4ull * i, k.was[i] * part);
        if (isRate) report("rapid fire: ms from shot to shot, before: ", "", static_cast<int64_t>(k.was[0] * 1000)), report("rapid fire: and now: ", "", static_cast<int64_t>(at<float>(place) * 1000));
    }
    void boxes(const Now& n) {
        const Calling calling(Fact::HeldItem);
        const uint64_t part = routine<uint64_t(uint32_t)>(Fact::PersonPart)(n.body.id()), owner = isPointer(part) ? at<uint64_t>(part + 0x1420) : 0;
        const uint64_t item = isPointer(owner) ? routine<uint64_t(uint64_t, int)>(Fact::HeldItem)(owner, at<int>(part + 0x14c0)) : 0;
        constexpr int isWeapon = 8;
        const uint64_t kind = isPointer(item) ? at<uint64_t>(item) : 0;
        if (!isPointer(kind) || at<int>(kind - 0x18) != isWeapon) return;
        const uint64_t weapon = at<uint64_t>(item + 0x40), states = isPointer(weapon) ? at<uint64_t>(weapon + 0xba0) : 0;
        if (!isPointer(states)) return;
        const int count = at<int>(states + 0x28);
        for (int i = 0; i < count && i < 3; i++) {
            const uint64_t state = at<uint64_t>(states + 0x10 + 8ull * i), pattern = isPointer(state) ? at<uint64_t>(state) : 0, shots = isPointer(pattern) ? at<uint64_t>(pattern + 0x30) : 0;
            const int rows = isPointer(shots) ? at<uint16_t>(pattern + 0x38) : 0;
            for (int r = 0; r < rows && r < 40; r++) {
                const uint64_t list = at<uint64_t>(shots + 0x18ull * r + 8);
                const int boxes = isPointer(list) ? at<uint16_t>(shots + 0x18ull * r + 0x10) : 0;
                for (int b = 0; b < boxes && b < 8; b++)
                    if (const uint64_t box = at<uint64_t>(list + 8ull * b); isPointer(box) && at<uint64_t>(box) == live(Fact::RecoilBox)) still(box + 0x10, 8);
            }
        }
    }
    Kept kept_[160] = {};
    int count_ = 0, rapid_ = 0;
    uint64_t next_ = 0;
};
constinit Steady steady = {};

// Who is the nearest to the middle of the screen, not one of ours, alive, and with nothing in between. How near is measured
// from the whole body, not from a point in it: beside somebody close there is always somebody far away with a smaller angle.
// And who is far away has to be nearer to the middle to count the same. No animals, unless they attack.
Handle victim(const Now& n, float widest, float farthest, bool onlyEnemies) {
    const Look look = lookNow(n);
    const Things all(Kind::Person);
    Handle best = {};
    float least_ = 1e9f;
    for (int i = 0; i < all.slots(); i++) {
        const Thing t = all[i];
        if (!t || t == n.body || !t.isOut()) continue;
        const bool isOfStory = n.inMission && !t.isStreet(); // may be a friend, so only when they fight us
        const Vec d = t.place() - look.eye;
        const float along = d.dot(look.ahead);
        if (along < 1.5f || along > farthest) continue;
        Vec beside = d - look.ahead * along;
        beside.z -= clamp(beside.z, -0.8f, 0.8f);
        const float angle = most(beside.size() - 0.35f, 0.0f) / along, off = angle + along * 0.0012f;
        if (angle >= widest || off >= least_) continue;
        const Handle h = handleOf(t);
        if (!h || cast::isOurs(h) || cars::isEscort(h) || native<bool>(Fact::IsDead, h, true) || ((onlyEnemies || isOfStory || !t.isHuman()) && !native<bool>(Fact::InCombat, h, n.player))) continue;
        Vec hit;
        if (lineHits(look.eye, t.place() + Vec{0, 0, 0.5f}, 1, n.player, hit)) continue;
        best = h, least_ = off;
    }
    return best;
}

// Where somebody's head is. The bone is asked for by the number it had in the game before, so the answer has to make sense.
Vec headOf(Handle h) {
    constexpr int head = 31086;
    const Vec middle = placeOf(h), bone = native<Vec>(Fact::BonePlace, h, head, Vec{});
    const Vec d = bone - middle;
    static bool isTold;
    const bool isGood = d.flat() < 1.1f && d.z > -0.9f && d.z < 1.1f && d.size() > 0.15f;
    if (!isTold) isTold = true, report("aim: the head is ", isGood ? "found" : "guessed");
    return isGood ? bone : middle + Vec{0, 0, 0.62f};
}

// With L2 held, the right stick is moved for the player until the middle of the screen is on a head, and keeps it there.
// How fast the camera turns for how much stick, and whether up is down, is learned while it does so.
// One pull of L2 is one person. It never goes to somebody else by itself: that takes a push of the stick, or L2 again.
class Lock {
public:
    void frame(const Now& n) {
        const bool aims = homing && !n.isDead && !n.car && (pad::held() & button::l2) && inHand(n.player);
        if (!aims) return end();
        const Look look = lookNow(n);
        const float yaw = headingOf(look.ahead), pitch = angleOfSine(clamp(look.ahead.z, -1, 1));
        const float dt = most(n.seconds, 0.004f);
        if (hasBefore_ && !native<bool>(Fact::IsShooting, n.player)) learn( // recoil is not the stick
            turned(yaw - yaw_) / dt, (pitch - pitch_) / dt);
        yaw_ = yaw, pitch_ = pitch, hasBefore_ = true;

        const Sticks s = pad::sticks();
        if (!since_) since_ = n.ms;
        if (size(s.rightX) > 0.6f || size(s.rightY) > 0.6f) target_ = {}, isDone_ = false, freeUntil_ = n.ms + 250; // the player wants somebody else
        if (n.ms < freeUntil_ || n.ms - since_ < 120) return rest(); // the camera comes closer first
        if (target_ && (!exists(target_) || native<bool>(Fact::IsDead, target_, true))) target_ = {}, isDone_ = true;
        if (isDone_) return rest();
        if (target_ && n.ms > seeAt_) {
            seeAt_ = n.ms + 200;
            Vec hit;
            isHidden_ = lineHits(look.eye, headOf(target_), 1, n.player, hit);
        }
        if (target_ && isHidden_) return rest(); // it waits for them
        if (!target_) {
            if (n.ms < nextAt_) return rest();
            nextAt_ = n.ms + 80, isHidden_ = hasGoal_ = false;
            target_ = homing == 1 ? victim(n, 0.12f, 90, false) : victim(n, 0.5f, 130, false);
            if (!target_) return rest();
        }
        const Vec d = headOf(target_) - look.eye;
        const float toYaw = headingOf(d), toPitch = angleOfSine(clamp(d.unit().z, -1, 1));
        // Somebody who runs is led: as fast as they move across the screen, and a bit of what is missing on top.
        if (hasGoal_) runYaw_ = mix(runYaw_, clamp(turned(toYaw - goalYaw_) / dt, -3, 3), 0.25f), runPitch_ = mix(runPitch_, clamp((toPitch - goalPitch_) / dt, -3, 3), 0.25f);
        else runYaw_ = runPitch_ = 0;
        goalYaw_ = toYaw, goalPitch_ = toPitch, hasGoal_ = true;
        const float x = -push(turned(toYaw - yaw), runYaw_, speedX_, dt), y = -push(toPitch - pitch, runPitch_, speedY_, dt) * upIs_;
        sentX_ = x, sentY_ = y;
        isSteering = true, pad::steerForGame(true, x, y);
    }
    void end() {
        if (isSteering) isSteering = false, pad::steerForGame(false, 0, 0);
        target_ = {}, hasBefore_ = hasGoal_ = isDone_ = isHidden_ = false, sentX_ = sentY_ = 0, freeUntil_ = nextAt_ = since_ = 0;
    }
    Handle target() const { return isHidden_ ? Handle{} : target_; }

private:
    void rest() { sentX_ = sentY_ = 0, hasGoal_ = false, pad::steerForGame(false, 0, 0); }
    static float push(float off, float run, float speed, float dt) {
        constexpr float least_ = 0.16f; // less than that the game does not feel
        const float v = clamp((off * 9 + run) / speed, -1, 1);
        // What the smallest push does in one frame is more than what is missing: it would swing from side to side.
        if (size(off) < most(0.004f, least_ * speed * dt * 0.75f) && size(v) < least_) return 0;
        return size(v) < 0.01f ? 0 : v > 0 ? least_ + v * (1 - least_) : -least_ + v * (1 - least_);
    }
    void learn(float yawSpeed, float pitchSpeed) {
        if (size(sentX_) > 0.35f && -yawSpeed * sentX_ > 0) speedX_ = clamp(mix(speedX_, size(yawSpeed / sentX_), 0.04f), 0.8f, 7);
        if (size(sentY_) < 0.3f) return;
        const float up = -pitchSpeed * sentY_ * upIs_; // positive: it does what we want
        if (up > 0.05f) speedY_ = clamp(mix(speedY_, size(pitchSpeed / sentY_), 0.04f), 0.5f, 6), wrong_ = 0;
        else if (up < -0.05f && ++wrong_ > 8) upIs_ = -upIs_, wrong_ = 0, report("aim: up is down");
    }

    Handle target_;
    float yaw_ = 0, pitch_ = 0, goalYaw_ = 0, goalPitch_ = 0, runYaw_ = 0, runPitch_ = 0, sentX_ = 0, sentY_ = 0, speedX_ = 2.6f, speedY_ = 1.8f, upIs_ = 1;
    int wrong_ = 0;
    bool hasBefore_ = false, hasGoal_ = false, isHidden_ = false, isDone_ = false; // done: they are dead
    uint64_t since_ = 0, freeUntil_ = 0, nextAt_ = 0, seeAt_ = 0;
};
constinit Lock aimLock = {};

void pullTrigger(const Now& n) {
    const bool aims = trigger && !n.isDead && !n.car && (pad::held() & button::l2) && inHand(n.player);
    if (aims && n.ms >= triggerAt) {
        // A finger that is lifted now and then, for weapons that shoot once for each pull.
        const bool wants = !isPushing && static_cast<bool>(victim(n, 0.004f, 160, trigger == 1));
        triggerAt = n.ms + (isPushing ? 50 : wants ? 90 : 40);
        if (wants != isPushing) isPushing = wants, pad::pushForGame(wants ? button::r2 : 0);
    } else if (!aims && isPushing) {
        isPushing = false, pad::pushForGame(0);
    }
}

void thrownCar(Handle h, int) {
    if (!h) return void(special = 0);
    const Now& n = powers::now();
    if (thrown.count == size(thrown.list)) thrown.drop(0);
    thrown.add(h);
    const Vec way = lookNow(n).ahead;
    native(Fact::Wake, h);
    turn(h, {angleOfSine(clamp(way.z, -1, 1)), 0, headingOf(way)}, way * 55 + Vec{0, 0, 3});
}

void doSpecial(const Now& n, const Vec& where, Handle what) {
    switch (special) {
    case 1: {
        const Vec back = (where - n.place).unit();
        if ((where - n.place).size() < 240) setPlace(n.player, where - back * 0.8f + Vec{0, 0, 1}), setVelocity(n.player, {});
        break;
    }
    case 2: {
        static constexpr uint64_t models[] = {0x2c2aed8cdc208c27, 0x81c17fd1616d25f4, 0x4c4015feb328af2c, 0x6ca96923a869ba29};
        const Look look = lookNow(n);
        if (maker::waiting() < 3) maker::add({.kind = Kind::Car, .model = models[static_cast<int>(chance() * 3.99f)], .place = n.place + look.ahead * 5.5f + Vec{0, 0, 0.6f}, .heading = headingOf(look.ahead), .done = thrownCar});
        break;
    }
    case 3:
        if (!what || what == n.car) break;
        if (isPerson(what)) native(Fact::ForceDeath, what, n.player, inHand(n.player));
        else if (thingOf(what).kind() == Kind::Car) native(Fact::CarExplode, what, true, false, Handle{});
        break;
    case 4:
        if (what && what != n.car) remove(what);
        break;
    case 5:
        if (!what || what == n.car) break;
        if (isPerson(what)) knockOver(what);
        native(Fact::Wake, what), setVelocity(what, {0, 0, 26});
        break;
    default: break;
    }
}

void onShot(const Now& n) {
    if (toys::portalGun) toys::portalShot();
    Vec where;
    Handle what;
    if (!aimedAt(n, 250, where, what)) return;
    if (homing && !isPerson(what))
        if (const Handle poor = pad::held() & button::l2 ? aimLock.target() : victim(n, homing == 1 ? 0.08f : 0.3f, 90, false)) {
            const Vec head = headOf(poor), way = (head - n.place).unit(), from = n.place + Vec{0, 0, 0.55f} + way * 0.9f;
            native(Fact::Bullet, from, head, 60, true, inHand(n.player), n.player, false, -1.0f, false);
            where = head, what = poor;
        }
    if (special) doSpecial(n, where, what);
    static constexpr int kinds[] = {-1, 0, 2, 21, 33, 10, 46, 49};
    const float far = (where - n.place).size();
    if (rounds && far > 7 && far < 245) native(Fact::Explode, where, kinds[rounds], 0, 1.0f, true, false, 0.6f);
    if (rounds == 4) native(Fact::Flash);
    if (force && exists(what) && what != n.car) { // the shot may have taken it away
        const Vec push = (where - n.place).unit() * static_cast<float>(force);
        native(Fact::Wake, what);
        setVelocity(what, velocityOf(what) + push + Vec{0, 0, static_cast<float>(force) * 0.35f});
    }
}

bool isOn() { return gift.isBusy() || waitingCount || endlessAmmo || noReload || rounds || noRecoil || noSpread || rapid || steady.isOn() || force || homing || toys::portalGun || isSteering || trigger || special || thrown.count || isPushing || hasRecoil || wasEndless || wasFull; }

void frame(const Now& n) {
    if (n.isDead) {
        if (isPushing) isPushing = false, pad::pushForGame(0);
        aimLock.end();
        return gift.cancel();
    }
    gift.frame(n);
    const bool isNew = holder != n.player;
    holder = n.player;
    if (n.ms > again || isNew) {
        again = n.ms + 300;
        if (endlessAmmo || wasEndless) native(Fact::AmmoEndless, n.player, endlessAmmo != 0), wasEndless = endlessAmmo;
        if (noReload || wasFull) native(Fact::ClipEndless, n.player, noReload != 0), wasFull = noReload;
        if (noRecoil && !hasRecoil && known(Fact::Recoil)) recoil = game<uint8_t>(Fact::Recoil), hasRecoil = true;
        if (hasRecoil) gameSet<uint8_t>(Fact::Recoil, noRecoil ? 0 : recoil), hasRecoil = noRecoil;
    }
    steady.frame(n);
    aimLock.frame(n);
    pullTrigger(n);
    armOthers(n);
    if (special != 2 && thrown.count) thrown.clear(1);
    if ((rounds || force || homing || special || toys::portalGun) && n.ms - shotAt > 90 && native<bool>(Fact::IsShooting, n.player)) shotAt = n.ms, onShot(n);
}

bool stop() {
    gift.cancel();
    endlessAmmo = noReload = rounds = noRecoil = noSpread = rapid = force = homing = trigger = special = 0;
    if (isPushing) isPushing = false, pad::pushForGame(0);
    aimLock.end();
    steady.giveBack();
    maker::cancel(thrownCar), waitingCount = 0;
    if (exists(holder) && wasEndless) native(Fact::AmmoEndless, holder, false);
    if (exists(holder) && wasFull) native(Fact::ClipEndless, holder, false);
    if (hasRecoil) gameSet<uint8_t>(Fact::Recoil, recoil);
    wasEndless = wasFull = hasRecoil = false;
    return thrown.clear();
}

}

const Power armsPower = {"Weapons", isOn, frame, stop};

void player::giveTo(Thing body, uint32_t id) {
    const uint64_t inventory = body ? routine<uint64_t(uint32_t)>(Fact::Inventory)(body.id()) : 0;
    const uint64_t holder = isPointer(inventory) ? at<uint64_t>(inventory + 0x18) : 0;
    if (!isPointer(holder)) return;
    alignas(16) static uint8_t item[0x90], options[0x70];
    __builtin_memset(item, 0, sizeof item), __builtin_memset(options, 0, sizeof options);
    const auto put = [](uint32_t place, uint32_t v) { __builtin_memcpy(item + place, &v, 4); };
    const int row = weapons.find(id);
    const bool isThrown = row >= 0 && weapons.rows[row].group == 6;
    put(0x64, id), put(0x70, 0xbc9403c8), put(0x74, isThrown ? 5 : 0), put(0x78, 0xa1212100);
    uint32_t request = 0;
    const Locked lock;
    routine<void(uint32_t*, uint64_t, const void*, const void*)>(Fact::WeaponGive)(&request, holder + 0x190, item, options);
}
uint32_t player::weaponInHand() { return inHand(powers::now().player); }
void player::equip(Handle who, uint32_t id) { native(Fact::WeaponEquipA, who, 1), native(Fact::WeaponEquipB, who, id, 1, 0, 0, 1, 0); }

void player::armSoon(Handle who, uint32_t weapon) {
    if (waitingCount < size(waitingFor)) waitingFor[waitingCount++] = {who, weapon, 0};
}

void player::useWeapon(int row) {
    gift.add(static_cast<uint32_t>(weapons.rows[row].key), true);
    say(weapons.name(row), "yours");
}

void player::allWeapons() {
    if (gift.isBusy()) return say("All weapons", "still coming");
    for (int i = 0; i < weapons.count; i++)
        if (weapons.rows[i].group < 7) gift.add(static_cast<uint32_t>(weapons.rows[i].key), false);
    say("All weapons", "coming one by one");
}

void player::keepGuns(int slot) {
    const Now& n = powers::now();
    const Saving saving;
    SavedGuns& g = saved().gun[slot];
    g = {};
    for (int i = 0; i < weapons.count && g.count < SavedGuns::most; i++)
        if (const auto id = static_cast<uint32_t>(weapons.rows[i].key); native<bool>(Fact::WeaponHas, n.player, id, 0, 0)) g.id[g.count++] = id;
    g.inHand = inHand(n.player);
    say("Loadout", g.count, g.count == 1 ? " weapon kept" : " weapons kept");
}
void player::useGuns(int slot) {
    const SavedGuns& g = saved().gun[slot];
    if (!g.count) return keepGuns(slot);
    if (gift.isBusy()) return say("Loadout", "still coming");
    for (uint32_t i = 0; i < g.count && i < SavedGuns::most; i++)
        if (g.id[i] != g.inHand && !native<bool>(Fact::WeaponHas, powers::now().player, g.id[i], 0, 0)) gift.add(g.id[i], false);
    if (g.inHand) gift.add(g.inHand, true);
    say("Loadout", g.count, " weapons");
}
void player::tellGuns(int slot, Text& out) {
    const SavedGuns& g = saved().gun[slot];
    if (!g.count) return void(out << "Free");
    const int row = weapons.find(g.inHand ? g.inHand : g.id[0]);
    out << (row < 0 ? "Weapon" : weapons.name(row));
    if (g.count > 1) out << " +" << g.count - 1;
}

constexpr Catalog weapons = {"All weapons", tables::weaponRows, size(tables::weaponRows), tables::weaponGroups, size(tables::weaponGroups), tables::weaponMakes, 0,
                             Icon::Gun, 1, "Take it", player::useWeapon};

}
