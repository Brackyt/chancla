#include "menu.h"
#include "parts.h"
#include "world.h"

namespace chancla {

int world::camera, world::distance = 8, world::viewAngle = 60, world::firstPerson, world::shake, world::effect, world::effectStrength = 100, world::saturation, world::contrast, world::exposure,
    world::bloom, world::warmth, world::grain;
constexpr const char* const world::cameraNames[] = {"The game's", "Drone behind", "Circling", "From above", "At the side", "Hero, from the front", "Roadside TV", "Free flight"};
constexpr const char* const world::effectNames[] = {"None", "Night vision", "Security camera", "Drone lens", "Arcade screen", "Flashback", "Bullet time", "Rampage", "Party", "Race", "Trip",
                                                    "Hell trip", "Nitro", "No colour", "Side scroller"};

namespace {

using namespace world;

enum Way { Own, Drone, Circle, Above, SideOn, Hero, Roadside, Free };

int number;       // of our camera, 0: none
bool isShown, holdsPlayer;
Handle held; // by the free camera
Vec eye, look;    // where it is and where it looks, smoothed
Vec post;         // of the roadside camera
float turnedBy, tilt, freeHeading;
Handle watched;
Vec watchFrom;
uint64_t watchUntil;
float watchAbove;
uint64_t filmUntil; // somebody else leads it

bool wantsOwn() { return camera != Own || watched; }

void endCamera() {
    if (number) {
        native(Fact::CamShow, false, true, 450, true, false, 0);
        native(Fact::CamDestroy, number, true);
        number = 0;
    }
    if (isShown && camera != Free) native(Fact::LoadAroundEnd);
    if (holdsPlayer) hold(held, false), native(Fact::LoadAroundEnd), pad::keepSticks(false), holdsPlayer = false;
    isShown = false;
}

bool begin() {
    constexpr uint32_t kind = 0x019286a9;
    eye = native<Vec>(Fact::CameraPlace);
    look = powers::now().place;
    number = native<int>(Fact::CamMake, kind, false);
    return number != 0;
}

// Not through a wall: stop in front of what stands between.
Vec freeOf(const Vec& from, const Vec& to, Handle ignore) {
    Vec hit;
    if (!lineHits(from, to, 1, ignore, hit)) return to;
    return hit - (to - from).unit() * 0.3f;
}

void aim(float angle) {
    const Vec way = (look - eye).unit();
    native(Fact::CamPlace, number, eye, false);
    native(Fact::CamTurn, number, Vec{clamp(angleOfSine(way.z), -1.55f, 1.55f), 0, headingOf(way)}, 2, false);
    native(Fact::CamAngle, number, angle);
    if (isShown) return;
    native(Fact::CamOn, number, true);
    native(Fact::CamShow, true, true, 350, true, false, 0);
    isShown = true;
}

void fly(const Now& n) {
    constexpr float slow = 14, fast = 70;
    if (!holdsPlayer) freeHeading = headingOf(look - eye), tilt = 0, holdsPlayer = true, held = n.mover(), hold(held, true), pad::keepSticks(true);
    if (held != n.mover()) hold(held, false), held = n.mover(), hold(held, true); // got in or out
    setVelocity(held, {});
    const Sticks s = pad::sticks();
    freeHeading -= s.rightX * 2.4f * n.seconds, tilt = clamp(tilt - s.rightY * 1.9f * n.seconds, -1.5f, 1.5f);
    const Vec f = {-sine(freeHeading) * cosine(tilt), cosine(freeHeading) * cosine(tilt), sine(tilt)};
    const float speed = mix(slow, fast, s.r2) * n.seconds;
    eye += (f * -s.leftY + beside(freeHeading) * s.leftX + Vec{0, 0, s.l2 * -0.8f}) * speed;
    look = eye + f * 10;
    native(Fact::LoadAround, eye, Vec{});
}

void place(const Now& n) {
    const Vec middle = n.moverThing().place() + Vec{0, 0, n.car ? 0.7f : 0.5f};
    const auto far = static_cast<float>(distance);
    const float s = 1 - 1 / (1 + 7 * n.seconds), speed = n.velocity.size();
    const Vec way = speed > 4 ? Vec{n.velocity.x, n.velocity.y, 0}.unit() : ahead(n.heading);
    Vec to = eye;
    switch (camera) {
    case Drone: to = middle - way * (far * (1.3f + speed * 0.012f)) + Vec{0, 0, far * 0.75f}; break;
    case Circle: turnedBy += n.seconds * 0.45f, to = middle + ahead(turnedBy) * far + Vec{0, 0, far * 0.3f}; break;
    case Above: to = middle + Vec{0, 0, far * 3.2f} - way * 0.5f; break;
    case SideOn: to = middle + Vec{way.y, -way.x, 0} * far + Vec{0, 0, 0.6f}; break;
    case Hero: to = middle + way * far * 0.8f + Vec{0, 0, -0.2f}; break;
    case Roadside:
        // Stands beside the road ahead and turns after the player. When he is through, the next one takes over.
        if ((post - middle).size() > most(32.0f, speed * 1.6f) || post.size() == 0) {
            post = middle + way * most(14.0f, speed * 1.1f) + Vec{way.y, -way.x, 0} * (chance() > 0.5f ? 7.0f : -7.0f) + Vec{0, 0, 1.6f + chance() * 3};
            float ground;
            if (surfaceBelow(post + Vec{0, 0, 6}, ground)) post.z = ground + 1.2f + chance() * 3;
            eye = post, look = middle;
        }
        to = post;
        break;
    default: break;
    }
    if (camera != Roadside) to = freeOf(middle, to, n.mover());
    eye = mix(eye, to, camera == Roadside ? 1 : s);
    look = mix(look, middle + n.velocity * (camera == Drone ? 0.12f : 0), clamp(s * 2, 0, 1));
    // A fast car must not leave the picture behind.
    if ((eye - middle).size() > far * 6 + 60) eye = to, look = middle;
}

// A shake goes on until somebody ends it. It starts at 1, as one of an earlier build may still be going.
constinit uint64_t joltUntil = 1;
bool isShaking;
void endShake() { native(Fact::CamShakeEnd, true), isShaking = false, joltUntil = 0; }

void lensFrame(const Now& n) {
    static uint64_t again;
    if (joltUntil && n.ms < joltUntil) return;
    if (joltUntil || (isShaking && !shake)) endShake(), again = 0;
    if (!shake || n.ms < again) return;
    isShaking = true;
    again = n.ms + 500;
    if (!native<bool>(Fact::CamShaking)) native(Fact::CamShake, joaat("hand_shake"), static_cast<float>(shake) / 25);
}

bool isOn() { return filmUntil || wantsOwn() || number || shake || isShaking || joltUntil; }

void frame(const Now& n) {
    lensFrame(n);
    if (watched && (n.ms > watchUntil || !exists(watched))) watched = {};
    const bool isBad = n.isDead || n.inScene;
    if (filmUntil && n.ms < filmUntil && !isBad) return;
    filmUntil = 0;
    if (isBad && camera != Own) camera = Own, say("Camera", "the game's again");
    if (!wantsOwn() || isBad) return watched = {}, endCamera();
    if (!number && !begin()) return void(camera = Own);
    if (holdsPlayer && camera != Free) endCamera(), begin();
    if (watched) {
        eye = watchFrom, look = mix(look, placeOf(watched) + Vec{0, 0, watchAbove}, isShown ? 0.3f : 1);
        return aim(48);
    }
    camera == Free ? fly(n) : place(n);
    aim(static_cast<float>(viewAngle));
}

constexpr uint32_t effects[] = {0, 0x8655eac1, joaat("Equipment_CCTVLens"), joaat("Equipment_DroneLens"), joaat("Overlay_ArcadeCabinetCRT"), joaat("MissionFlashback"), joaat("Player_BulletTime"),
                                joaat("Player_Rampage"), joaat("PartyMode_01"), joaat("RacePulse"), joaat("LOGtrip"), joaat("hellTrip"), joaat("Vehicle_NitrousBoost"), joaat("HUD_Desat"),
                                joaat("ArcadeGame_SideScroller_Base")};
struct Slider { int* value; uint32_t key; };
constexpr Slider sliders[] = {{&saturation, 0x2ba93730}, {&contrast, 0x71e83fea}, {&exposure, 0x21503bc7}, {&bloom, 0x266e317b}, {&warmth, 0xcc6151cd}, {&grain, 0xd1f4b132}};
bool sliderOn[size(sliders)];

}

const Power cameraPower = {"Camera", isOn, frame, [] {
                               camera = Own, watched = {}, shake = 0, effect = 0;
                               endCamera(), endShake();
                               for (const Slider& s : sliders) *s.value = 0;
                               lookChanged(), effectChanged();
                               if (firstPerson) firstPerson = 0, firstPersonChanged();
                               return true;
                           }};

void world::jolt(float strength) {
    native(Fact::CamShake, joaat("hand_shake"), strength);
    joltUntil = nowMs() + 400;
}

void world::watch(Handle what, const Vec& from, uint32_t ms, float above) {
    if (camera == Free) return;
    watched = what, watchFrom = from, watchUntil = nowMs() + ms, watchAbove = above;
}
void world::film(const Vec& from, const Vec& to, float angle) {
    if (holdsPlayer) endCamera();
    if (!number && !begin()) return;
    eye = from, look = to, filmUntil = nowMs() + 300;
    aim(angle);
}
void world::filmEnd() {
    if (filmUntil || holdsPlayer) filmUntil = 0, endCamera();
}
bool world::isWatching() { return static_cast<bool>(watched); }

void world::toCamera() {
    if (camera != Free || !holdsPlayer) return say("Camera", "only in free flight");
    const Handle who = held;
    camera = Own;
    endCamera();
    setPlace(who, eye), setVelocity(who, {});
    say("Camera", "here you are");
}

void world::lookChanged() {
    for (int i = 0; i < size(sliders); i++) {
        const int v = *sliders[i].value;
        if (v == 0 && sliderOn[i]) native(Fact::SliderOff, sliders[i].key), sliderOn[i] = false;
        if (v == 0) continue;
        if (!sliderOn[i]) native(Fact::SliderOn, sliders[i].key), sliderOn[i] = true;
        native(Fact::SliderStrength, sliders[i].key, v > 0 ? 1 : 0, static_cast<float>(v > 0 ? v : -v) / 100);
    }
}

void world::effectChanged() {
    static bool wasOn;
    if (effect) native(Fact::EffectOn, effects[effect]), native(Fact::EffectStrength, static_cast<float>(effectStrength) / 100), wasOn = true;
    else if (wasOn) native(Fact::EffectOff), wasOn = false;
}
void world::firstPersonChanged() { native(Fact::CamFirst, firstPerson != 0); }

}
