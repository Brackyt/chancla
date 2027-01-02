// The controller. The game reads it on a thread of its own, so this only notes what is held and hides what is ours.
#include "maths.h"
#include "parts.h"

namespace chancla {

namespace {

constexpr int mostPads = 4;
struct Pad {
    int handle;
    uint32_t held;
    bool used;
};
Pad pads[mostPads];

uint32_t heldNow, pressed;
uint32_t taken;   // while the menu says so
uint32_t toys[4]; // while a toy says so
uint32_t latched; // until released
uint32_t pushed;  // by a power, not by a finger
uint32_t lifted;  // by a power, with a finger still on them
uint32_t steered; // the right stick, by a power: 0x10000 and both bytes
bool sticksTaken, rightTaken;
uint32_t stickBytes = 0x80808080, triggerBytes;

// Where the fingers are comes from the layout of the older console, which nobody has tried on this one. So a finger only
// counts when the numbers make sense, and after the pad was seen empty.
class Finger {
public:
    void look(const uint8_t* sample) {
        const uint8_t count = sample[0x34];
        uint16_t x, y;
        __builtin_memcpy(&x, sample + 0x3c, 2), __builtin_memcpy(&y, sample + 0x3e, 2);
        const uint8_t id = sample[0x40];
        if (count == 0) sawEmpty_ = true;
        if (count == 0 || count > 2 || x > 1920 || y > 1080 || !sawEmpty_) {
            isDown_ = false;
            return;
        }
        if (isDown_ && id == id_) {
            __atomic_fetch_add(&slidX, x - x_, __ATOMIC_ACQ_REL);
            __atomic_fetch_add(&slidY, y - y_, __ATOMIC_ACQ_REL);
        }
        isDown_ = true, id_ = id, x_ = x, y_ = y;
    }
    int slidX = 0, slidY = 0;

private:
    bool isDown_ = false, sawEmpty_ = false;
    uint8_t id_ = 0;
    int x_ = 0, y_ = 0;
};
Finger finger;

Pad* find(int handle) {
    for (Pad& p : pads)
        if (p.used && p.handle == handle) return &p;
    for (Pad& p : pads)
        if (!p.used) {
            p = {handle, 0, true};
            return &p;
        }
    return nullptr;
}

float stick(int shift) {
    const float v = (static_cast<float>(peek(stickBytes) >> shift & 255) - 127.5f) / 127.5f;
    constexpr float dead = 0.12f;
    return size(v) < dead ? 0 : (v - (v > 0 ? dead : -dead)) / (1 - dead);
}

}

namespace pad {
uint32_t held() { return peek(heldNow); }
uint32_t takePressed() { return __atomic_exchange_n(&pressed, 0, __ATOMIC_ACQ_REL); }
Sticks sticks() {
    const uint32_t t = peek(triggerBytes);
    return {stick(0), stick(8), stick(16), stick(24), static_cast<float>(t & 255) / 255, static_cast<float>(t >> 8 & 255) / 255};
}
void takeSlide(float& x, float& y) {
    x = static_cast<float>(__atomic_exchange_n(&finger.slidX, 0, __ATOMIC_ACQ_REL)) / 1920;
    y = static_cast<float>(__atomic_exchange_n(&finger.slidY, 0, __ATOMIC_ACQ_REL)) / 1920;
}
uint32_t forToys() { return peek(toys[0]) | peek(toys[1]) | peek(toys[2]) | peek(toys[3]); }
uint32_t kept() { return peek(taken) | forToys() | peek(latched); }
void keepFromGame(uint32_t buttons) {
    // Those that are given back while a finger is still on them would look like a new press to the game.
    const uint32_t before = __atomic_exchange_n(&taken, buttons, __ATOMIC_ACQ_REL);
    keepUntilReleased(before & ~buttons);
}
void keepForToy(uint32_t buttons, int toy) {
    const uint32_t before = __atomic_exchange_n(&toys[toy], buttons, __ATOMIC_ACQ_REL);
    keepUntilReleased(before & ~buttons);
}
void keepUntilReleased(uint32_t buttons) { __atomic_fetch_or(&latched, buttons & held(), __ATOMIC_ACQ_REL); }
void pushForGame(uint32_t buttons) { post(pushed, buttons); }
void liftForGame(uint32_t buttons) { post(lifted, buttons); }
void steerForGame(bool on, float x, float y) {
    const auto byte = [](float v) { return static_cast<uint32_t>(clamp(127.5f + v * 127.5f, 0, 255)); };
    post(steered, on ? 0x10000 | byte(x) | byte(y) << 8 : 0u);
}
void keepSticks(bool on) { post(sticksTaken, on); }
void keepRightStick(bool on) { post(rightTaken, on); }
}

extern "C" void chancla_after_pad(int handle, uint8_t* sample, int result) {
    constexpr uint32_t systemBit = 0x80000000;
    constexpr int stickPlace = 4, l2 = 8, r2 = 9, connected = 0x4c;
    Link& l = link();
    if (wish() != Wish::Run) {
        __atomic_fetch_or(&l.left, 1u << hookPad, __ATOMIC_ACQ_REL);
        return;
    }
    if (result != 0 || !sample) return;
    Pad* const p = find(handle);
    if (!p) return;
    uint32_t& buttons = *reinterpret_cast<uint32_t*>(sample);
    const uint32_t now = sample[connected] ? buttons & ~systemBit : 0;
    if (sample[connected]) {
        uint32_t s;
        __builtin_memcpy(&s, sample + stickPlace, 4);
        post(stickBytes, s);
        post(triggerBytes, static_cast<uint32_t>(sample[l2]) | static_cast<uint32_t>(sample[r2]) << 8);
        finger.look(sample);
        __atomic_fetch_add(&l.padReads, 1, __ATOMIC_RELAXED);
    }
    __atomic_fetch_or(&pressed, now & ~p->held, __ATOMIC_ACQ_REL);
    p->held = now;
    uint32_t all = 0;
    for (const Pad& each : pads) all |= each.held;
    post(heldNow, all);
    post(l.held, all);
    __atomic_fetch_and(&latched, all, __ATOMIC_ACQ_REL);
    if (isPaused()) return;
    if (peek(sticksTaken) && sample[connected]) {
        constexpr uint32_t middle = 0x80808080;
        __builtin_memcpy(sample + stickPlace, &middle, 4);
        sample[l2] = sample[r2] = 0;
        buttons &= ~(button::l2 | button::r2);
    }
    else if (peek(rightTaken) && sample[connected]) sample[6] = sample[7] = 0x80;
    else if (const uint32_t s = peek(steered); s && sample[connected] && (now & button::l2)) {
        constexpr int rightStick = 6, byHand = 90;
        const int x = sample[rightStick] - 128, y = sample[rightStick + 1] - 128;
        if (x * x + y * y < byHand * byHand) sample[rightStick] = static_cast<uint8_t>(s), sample[rightStick + 1] = static_cast<uint8_t>(s >> 8);
    }
    const uint32_t hide = (pad::kept() | peek(lifted)) & ~systemBit;
    if (const uint32_t more = peek(pushed) & ~hide; more && now) { // only on the pad that is in use
        buttons |= more;
        if (more & button::r2) sample[r2] = 255;
    }
    if (!now && !sample[l2] && !sample[r2]) return;
    buttons &= ~hide;
    if (hide & button::l2) sample[l2] = 0; // also a light pull, which is no button yet
    if (hide & button::r2) sample[r2] = 0;
}

}
