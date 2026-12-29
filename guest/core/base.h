// Small things that all of our code in the game uses. There is no standard library in there.
#pragma once
#include <stdint.h>

#include "link.h"

extern "C" chancla::Link chancla_link;

namespace chancla {

inline Link& link() { return chancla_link; }
inline Saved& saved() { return chancla_link.saved; }

template <class T> T peek(const T& at) {
    T value;
    __atomic_load(&at, &value, __ATOMIC_ACQUIRE);
    return value;
}
template <class T> void post(T& at, T value) { __atomic_store(&at, &value, __ATOMIC_RELEASE); }

inline Wish wish() { return static_cast<Wish>(peek(link().wish)); }

// Whoever comes second goes away. Nobody waits: these are the game's own threads.
class Door {
public:
    bool enter() { return !__atomic_exchange_n(&busy_, true, __ATOMIC_ACQUIRE); }
    void leave() { __atomic_store_n(&busy_, false, __ATOMIC_RELEASE); }

private:
    bool busy_ = false;
};

#ifdef __x86_64__
inline uint64_t cycles() { return __builtin_ia32_rdtsc(); }
#else
uint64_t cycles(); // only in tests on another kind of computer
#endif
inline uint64_t nowMs() {
    const Link& l = link();
    return l.clock ? peek(*reinterpret_cast<const uint64_t*>(l.clock)) : cycles() / l.cyclesPerMs;
}

inline uint64_t live(Fact fact) { return link().live[static_cast<uint32_t>(fact)]; }
inline bool known(Fact fact) { return live(fact) != 0; }
template <Fact... facts> bool have() { return (known(facts) && ...); }

template <class T> T at(uint64_t place) { return *reinterpret_cast<const volatile T*>(place); }
template <class T> void putAt(uint64_t place, T value) { *reinterpret_cast<volatile T*>(place) = value; }
template <class T> T game(Fact fact) { return known(fact) ? at<T>(live(fact)) : T(); }
template <class T> void gameSet(Fact fact, T value) { if (known(fact)) putAt<T>(live(fact), value); }

// Could this be an object of the game? Data only, never code.
bool isPointer(uint64_t p);
// Goes from pointer to pointer, and ends at 0 as soon as one cannot be right.
inline uint64_t follow(uint64_t from) { return from; }
template <class... More> uint64_t follow(uint64_t from, uint64_t place, More... more) {
    return isPointer(from) ? follow(at<uint64_t>(from + place), more...) : 0;
}

// Builds a text in a fixed buffer. What does not fit is cut off.
class Text {
public:
    Text(char* room, uint32_t size) : start_(room), at_(room), end_(room + size - 1) { *at_ = 0; }
    template <uint32_t n> explicit Text(char (&room)[n]) : Text(room, n) {}

    Text& operator<<(const char* s);
    Text& operator<<(char c);
    Text& operator<<(int64_t v);
    Text& operator<<(int v) { return *this << static_cast<int64_t>(v); }
    Text& operator<<(uint32_t v) { return *this << static_cast<int64_t>(v); }
    Text& operator<<(uint64_t v) { return *this << static_cast<int64_t>(v); }
    Text& hex(uint64_t v, int digits = 0);
    Text& tenths(float v); // 12.3
    const char* c_str() const { return start_; }
    int size() const { return static_cast<int>(at_ - start_); }

private:
    char *start_, *at_, *end_;
};

// One line for the loader's log. From any thread.
void report(const char* a, const char* b = "", int64_t number = INT64_MIN);

int length(const char* s);
inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; }
// The game's 32-bit number of a name.
constexpr uint32_t joaat(const char* s, uint32_t h = 0) {
    for (; *s; s++) {
        h += static_cast<uint8_t>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10, h ^= h >> 6;
    }
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}

template <class T> constexpr T least(T a, T b) { return a < b ? a : b; }
template <class T> constexpr T most(T a, T b) { return a > b ? a : b; }
template <class T, int n> constexpr int size(const T (&)[n]) { return n; }

}
