// Our code for the game, built for this computer with every check of memory that the compiler has. The real loader puts
// it into the pretended game: only the machine code itself is another one.
#ifdef SIM_NATIVE
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <unistd.h>

#include <cstring>

#include "image.h"
#include "rooms.h"

// Several copies of our code are loaded on purpose.
extern "C" const char* __asan_default_options() { return "detect_odr_violation=0:detect_leaks=0"; }

namespace sim {
namespace {

// Everything that our code can change, as it was when it was loaded. Going back to that is much faster than loading again.
struct Before {
    uint8_t* place;
    std::vector<uint8_t> bytes;
};
__attribute__((no_sanitize("address"))) void copyAll(uint8_t* to, const uint8_t* from, size_t n) {
    for (size_t i = 0; i < n; i += 8) *reinterpret_cast<volatile uint64_t*>(to + i) = *reinterpret_cast<const volatile uint64_t*>(from + i);
}
std::vector<Before> whatCanChange(const void* inside) {
    std::vector<Before> all;
    Dl_info info;
    dladdr(inside, &info);
    const auto* head = static_cast<const mach_header_64*>(info.dli_fbase);
    const auto* at = reinterpret_cast<const uint8_t*>(head + 1);
    for (uint32_t i = 0; i < head->ncmds; i++, at += reinterpret_cast<const load_command*>(at)->cmdsize) {
        const auto* segment = reinterpret_cast<const segment_command_64*>(at);
        if (segment->cmd != LC_SEGMENT_64 || std::strcmp(segment->segname, "__DATA") != 0) continue;
        all.push_back({reinterpret_cast<uint8_t*>(reinterpret_cast<uint64_t>(head) + segment->vmaddr), std::vector<uint8_t>(segment->vmsize)});
        copyAll(all.back().bytes.data(), all.back().place, segment->vmsize);
    }
    return all;
}

struct Guest {
    bool isUsed = false;
    std::vector<Before> before;
    void* library = nullptr;
    uint8_t* room = nullptr;
    uint64_t there = 0, size = 0;
    uint64_t entry[chancla::hookCount] = {};
    chancla::Link* link = nullptr;
    void (*afterScript)() = nullptr;
    void (*afterRender)(uint64_t) = nullptr;
    void (*afterPad)(int, uint8_t*, int) = nullptr;
    void (*afterLaw)(uint64_t, uint64_t, uint64_t, const uint64_t*) = nullptr;
};
constexpr int most = 4;
Guest guests[most];

struct Inside {
    Inside(const Guest& g, int hook) : cell(g.link->cell(static_cast<uint32_t>(hook))) {
        makeReal(*g.link);
        __atomic_fetch_add(&cell.inside, 1, __ATOMIC_SEQ_CST), __atomic_fetch_add(&cell.calls, 1, __ATOMIC_SEQ_CST);
        if (!__atomic_load_n(&cell.original, __ATOMIC_ACQUIRE)) printf("FAIL  a hook without the game's own routine\n"), exit(1);
    }
    ~Inside() { __atomic_fetch_sub(&cell.inside, 1, __ATOMIC_SEQ_CST); }
    chancla::HookCell& cell;
};
// As entry.S does it: the game's own routine first, then ours.
template <int n> uint64_t renderWay(uint64_t holder) {
    const Inside in(guests[n], chancla::hookRender);
    const uint64_t r = reinterpret_cast<uint64_t (*)(uint64_t)>(original(in.cell.original))(holder);
    return guests[n].afterRender(holder), r;
}
template <int n> int padWay(int handle, uint8_t* sample) {
    const Inside in(guests[n], chancla::hookPad);
    const int r = reinterpret_cast<int (*)(int, uint8_t*)>(original(in.cell.original))(handle, sample);
    return guests[n].afterPad(handle, sample, r), r;
}
template <int n> uint64_t scriptWay(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    const Inside in(guests[n], chancla::hookScript);
    const uint64_t r = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)>(original(in.cell.original))(a, b, c, d, e, f);
    return guests[n].afterScript(), r;
}
template <class T> uint64_t number(T* f) { return reinterpret_cast<uint64_t>(f); }

}

uint8_t* newRoom(size_t size) {
    static int count;
    Guest* g = nullptr;
    for (Guest& each : guests) if (!each.isUsed) { g = &each; break; }
    if (!g) return nullptr;
    g->isUsed = true;
    if (g->library) {
        for (const Before& b : g->before) copyAll(b.place, b.bytes.data(), b.bytes.size());
        return g->room;
    }
    // Loaded anew each time, so that it always starts as it does in a game that was just started.
    const std::string name = "build/native/run-" + std::to_string(getpid()) + "-" + std::to_string(++count) + ".dylib";
    std::system(("cp -c build/native/guest.dylib " + name).c_str());
    g->library = dlopen(name.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!g->library) printf("FAIL  %s\n", dlerror()), exit(1);
    unlink(name.c_str());
    g->room = static_cast<uint8_t*>(dlsym(g->library, "chancla_room"));
    g->link = static_cast<chancla::Link*>(dlsym(g->library, "chancla_link"));
    g->size = *static_cast<unsigned*>(dlsym(g->library, "chancla_size"));
    if (g->size != size || reinterpret_cast<uint8_t*>(g->link) != g->room + *static_cast<unsigned*>(dlsym(g->library, "chancla_at"))) printf("FAIL  build it again: the room has another size\n"), exit(1);
    g->afterScript = reinterpret_cast<void (*)()>(dlsym(g->library, "chancla_after_script"));
    g->afterRender = reinterpret_cast<void (*)(uint64_t)>(dlsym(g->library, "chancla_after_render"));
    g->afterPad = reinterpret_cast<void (*)(int, uint8_t*, int)>(dlsym(g->library, "chancla_after_pad"));
    g->afterLaw = reinterpret_cast<void (*)(uint64_t, uint64_t, uint64_t, const uint64_t*)>(dlsym(g->library, "chancla_after_law"));
    g->before = whatCanChange(g->room);
    return g->room;
}
void roomIsAt(uint8_t* room, uint64_t there, const chancla::Image& image) {
    for (Guest& g : guests)
        if (g.isUsed && g.room == room) {
            g.there = there;
            for (uint32_t i = 0; i < chancla::hookCount; i++) g.entry[i] = there + image.entryAt(static_cast<chancla::HookId>(i));
        }
}
void forgetRooms() {
    for (Guest& g : guests) g.isUsed = false, g.there = 0;
}
std::vector<chancla::Range> roomRanges() {
    std::vector<chancla::Range> all;
    for (const Guest& g : guests)
        if (g.there) all.push_back({g.there, g.there + g.size, 3});
    return all;
}
uint64_t roomBehind(uint64_t place, size_t size) {
    for (const Guest& g : guests)
        if (g.there && place >= g.there && place + size <= g.there + g.size) return number(g.room) + place - g.there;
    return 0;
}
bool enterFrame(uint64_t to, uint64_t lock) {
    for (const Guest& g : guests) {
        if (!g.there || to != g.entry[chancla::hookFrame]) continue;
        const Inside in(g, chancla::hookFrame);
        if (in.cell.original != world().live(Fact::LockTake)) printf("FAIL  the frame call has another routine\n"), exit(1);
        realLockTake(lock);
        g.afterScript();
        return true;
    }
    return false;
}
bool enterLaw(uint64_t to, uint64_t lock, uint64_t* answer) {
    for (const Guest& g : guests) {
        if (!g.there || to != g.entry[chancla::hookLaw]) continue;
        const Inside in(g, chancla::hookLaw);
        if (in.cell.original != world().live(Fact::LockDrop)) printf("FAIL  the law answer has another routine\n"), exit(1);
        realLockDrop(lock);
        g.afterLaw(lock, 0, 0, answer);
        return true;
    }
    return false;
}
template <int... n> uint64_t ways(uint64_t v, std::integer_sequence<int, n...>) {
    uint64_t found = 0;
    ((found = guests[n].there && v == guests[n].entry[chancla::hookRender]   ? number(renderWay<n>)
              : guests[n].there && v == guests[n].entry[chancla::hookPad]    ? number(padWay<n>)
              : guests[n].there && v == guests[n].entry[chancla::hookScript] ? number(scriptWay<n>)
                                                                        : found), ...);
    return found;
}
uint64_t entryBehind(uint64_t v) { return ways(v, std::make_integer_sequence<int, most>()); }

}
#endif
