#include "pictures.h"

#include "menu.h"
#include "parts.h"
#include "powers.h"

namespace chancla {

namespace {

constexpr int most_ = 8, mostShown = 7;
constexpr uint32_t entrySize = 0x50, entries = 400, countAt = 0x7d00, listSize = 0x7d08;

struct Loaded {
    uint64_t name;
    int slot; // -1: the game has no such picture
    uint32_t lastFrame;
    bool isReady;
};
constinit Loaded loaded[most_] = {};
uint32_t frameNumber;

struct Entries {
    uint8_t bytes[mostShown][entrySize];
    int count;
};
Entries drawn, waiting;
constinit Door door = {};

Loaded* get(uint64_t name) {
    Loaded* oldest = nullptr;
    for (Loaded& l : loaded) {
        if (l.name == name) return &l;
        if (!l.name && (!oldest || oldest->name)) oldest = &l;
    }
    if (!oldest || oldest->name) return nullptr; // all in use: the next frames free one
    struct alignas(16) { uint64_t a; uint32_t count, b, bytes, c; uint64_t d[2]; uint64_t name; } request = {0, 1, 0, 8, 0, {}, name};
    static_assert(sizeof request == 0x30);
    *oldest = {name, routine<int32_t(const void*)>(Fact::PictureAsk)(&request), frameNumber, false};
    return oldest;
}

void drop(Loaded& l) {
    if (l.name && l.slot >= 0) routine<void(int32_t)>(Fact::PictureFree)(l.slot);
    l = {};
}

bool isUsable() { return have<Fact::PictureAsk, Fact::PictureFree, Fact::PictureLoaded, Fact::Sprite, Fact::Sprites, Fact::FrameFlip>(); }

void frame(const Now&) {
    constexpr uint32_t patience = 8; // the game may still be drawing it
    frameNumber++;
    for (Loaded& l : loaded)
        if (l.name && frameNumber - l.lastFrame > patience) drop(l);
    if (door.enter()) {
        waiting = drawn;
        door.leave();
    }
    drawn.count = 0;
}

bool stop() {
    for (Loaded& l : loaded) drop(l);
    if (!door.enter()) return false;
    waiting.count = drawn.count = 0;
    door.leave();
    return true;
}

}

const Power picturePower = {"Pictures", [] { return true; }, frame, stop};

bool pictures::isReady(uint64_t name) {
    for (const Loaded& l : loaded)
        if (name && l.name == name) return l.isReady;
    return false;
}

void pictures::show(uint64_t name, float x, float y, float w, float h, float alpha, bool isShown) {
    if (!name || !isUsable()) return;
    Loaded* const l = get(name);
    if (!l) return;
    l->lastFrame = frameNumber;
    if (l->slot < 0) return;
    if (!l->isReady) l->isReady = native<bool>(Fact::PictureLoaded, name);
    if (!l->isReady || !isShown || alpha <= 0.02f || drawn.count == mostShown) return;
    const uint64_t list = live(Fact::Sprites) + (game<uint32_t>(Fact::FrameFlip) & 1) * listSize;
    const uint32_t before = at<uint32_t>(list + countAt);
    if (before + 40 > entries) return;
    native(Fact::Sprite, name, name, x / 1920, y / 1080, w / 1920, h / 1080, 0.0f, 255, 255, 255, static_cast<int>(alpha * 255), 0.0f, 0.0f, 1.0f, 1.0f);
    if (at<uint32_t>(list + countAt) != before + 1) return;
    __builtin_memcpy(drawn.bytes[drawn.count++], reinterpret_cast<const void*>(list + before * entrySize), entrySize);
}

void pictures::refill() {
    if (!have<Fact::Sprites, Fact::FrameShown>() || isPaused() || !door.enter()) return;
    const uint64_t list = live(Fact::Sprites) + (game<uint32_t>(Fact::FrameShown) & 1) * listSize;
    for (int i = 0; i < waiting.count; i++) {
        const uint32_t count = at<uint32_t>(list + countAt);
        bool isThere = count >= entries;
        for (uint32_t n = 0; n < count && !isThere; n++) isThere = __builtin_memcmp(reinterpret_cast<const void*>(list + n * entrySize), waiting.bytes[i], entrySize) == 0;
        if (isThere) continue;
        __builtin_memcpy(reinterpret_cast<void*>(list + count * entrySize), waiting.bytes[i], entrySize);
        putAt<uint32_t>(list + countAt, count + 1);
    }
    door.leave();
}

}
