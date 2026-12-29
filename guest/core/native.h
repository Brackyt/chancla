// Calls to the routines that the game made for its own scripts. Only from the script thread.
#pragma once
#include "base.h"
#include "maths.h"

namespace chancla {

// Somebody or something in the game's world.
struct Handle {
    uint64_t low = 0, high = 0;
    explicit operator bool() const { return low != 0; }
    bool operator==(const Handle&) const = default;
};

namespace detail {

struct Call {
    uint64_t* arguments;
    uint64_t* result;
    int32_t count;
    uint8_t rest[0x34];
};
static_assert(sizeof(Call) == 0x48);

struct Cells {
    alignas(16) uint64_t cell[20] = {};
    int32_t count = 0;

    void add(int v) { cell[count++] = static_cast<uint64_t>(static_cast<int64_t>(v)); }
    void add(uint32_t v) { cell[count++] = v; }
    void add(uint64_t v) { cell[count++] = v; }
    void add(bool v) { cell[count++] = v; }
    void add(float v) { cell[count++] = __builtin_bit_cast(uint32_t, v); }
    void add(Handle v) { cell[count++] = v.low, cell[count++] = v.high; }
    void add(const Vec& v) { __builtin_memcpy(&cell[count], &v, 16), count += 2; }
    template <class T> void add(T* v) { cell[count++] = reinterpret_cast<uint64_t>(v); }
};

void call(Fact which, Call& call);

}

// Without this native in this version of the game nothing happens, and the answer is 0.
template <class Result = void, class... Arguments> Result native(Fact which, Arguments... arguments) {
    detail::Cells in;
    alignas(16) uint64_t out[4] = {};
    (in.add(arguments), ...);
    detail::Call call = {in.cell, out, in.count, {}};
    detail::call(which, call);
    if constexpr (__is_same(Result, bool)) return (out[0] & 0xff) != 0;
    else if constexpr (__is_same(Result, int)) return static_cast<int>(out[0]);
    else if constexpr (__is_same(Result, uint32_t)) return static_cast<uint32_t>(out[0]);
    else if constexpr (__is_same(Result, uint64_t)) return out[0];
    else if constexpr (__is_same(Result, float)) return __builtin_bit_cast(float, static_cast<uint32_t>(out[0]));
    else if constexpr (__is_same(Result, Handle)) return {out[0], out[1]};
    else if constexpr (__is_same(Result, Vec)) {
        Vec v;
        __builtin_memcpy(&v, out, 16);
        return v;
    }
}

// An inner routine of the game, by its type.
template <class Signature> Signature* routine(Fact fact) { return reinterpret_cast<Signature*>(live(fact)); }

// While one of these is there, the loader knows which inner routine of the game is at work, should the game close in it.
class Calling {
public:
    explicit Calling(Fact which) : before_(link().calling) { post(link().calling, static_cast<uint32_t>(which) + 1); }
    ~Calling() { post(link().calling, before_); }
    Calling(const Calling&) = delete;

private:
    uint32_t before_;
};

// The game's own lock, for the few inner routines that do not take it themselves.
class Locked {
public:
    Locked() { routine<void(uint64_t)>(Fact::LockTake)(live(Fact::GameLock)); }
    ~Locked() { routine<void(uint64_t)>(Fact::LockDrop)(live(Fact::GameLock)); }
    Locked(const Locked&) = delete;
};

}
