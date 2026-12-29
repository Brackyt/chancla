// The console's own keyboard, opened the way the game itself does it. The world goes on while it is there.
#include "native.h"
#include "parts.h"
#include "powers.h"

namespace chancla {

namespace {

enum State : int32_t { typing = 0, done = 1 };
bool isWaiting, hasText;
uint64_t openedAt;

int32_t state() { return game<int32_t>(Fact::KeyboardState); }

}

bool keyboard::isOpen() { return isWaiting; }

bool keyboard::open(const char* title) {
    if (!have<Fact::KeyboardOpen, Fact::KeyboardState, Fact::KeyboardBusy, Fact::KeyboardText>()) return false;
    if (isWaiting || state() == typing || game<uint8_t>(Fact::ConsoleWindow) != 0) return false;
    static char16_t wide[24], start[2];
    int n = 0;
    for (; title[n] && n < size(wide) - 1; n++) wide[n] = static_cast<char16_t>(title[n]);
    wide[n] = 0;
    alignas(16) static struct { int32_t a, user; const char16_t* title; uint64_t b; const char16_t* text; int32_t most, c, d, e; } request;
    static_assert(sizeof request == 0x30);
    request = {0, -1, wide, 0, start, 30, -1, -1, 2};
    routine<void(const void*)>(Fact::KeyboardOpen)(&request);
    if (state() != typing) return false;
    isWaiting = true, hasText = false, openedAt = nowMs();
    return true;
}

void keyboard::frame() {
    constexpr uint64_t forever = 5 * 60 * 1000;
    if (!isWaiting) return;
    const bool isOver = state() != typing && !(state() == done && game<uint8_t>(Fact::KeyboardBusy) != 0);
    if (!isOver && nowMs() - openedAt < forever) return;
    isWaiting = false;
    hasText = state() == done;
}

bool keyboard::take(char* text, int size) {
    if (!hasText) return false;
    hasText = false;
    Text out(text, static_cast<uint32_t>(size));
    const uint64_t from = live(Fact::KeyboardText);
    for (uint64_t i = 0; i < 60; i++) {
        const char c = at<char>(from + i);
        if (!c) break;
        out << (c >= 32 && c < 127 ? c : ' ');
    }
    return *text != 0;
}

}
