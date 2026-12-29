// The game's own user interface engine, as far as we use it: making things in its movie of the HUD.
#pragma once
#include "base.h"

namespace chancla {

// How the engine passes values. It remembers where its objects are kept, so one that holds an object must never move.
class Item {
public:
    constexpr Item() = default;
    explicit Item(double v) : type_(5), data_(__builtin_bit_cast(uint64_t, v)) {}
    explicit Item(bool v) : type_(2), data_(v) {}
    explicit Item(const char* v) : type_(6), data_(reinterpret_cast<uint64_t>(v)) {}

    bool isObject() const { return (type_ & 0x40) != 0 && data_ != 0; }
    uint64_t object() const { return data_; }
    // For when the movie is gone, and with it everything that was in it.
    void forget() { *this = Item(); }

private:
    [[maybe_unused]] uint64_t chain_[2] = {~0ull, ~0ull}, inner_ = 0;
    uint32_t type_ = 0;
    [[maybe_unused]] uint32_t zero_ = 0;
    uint64_t data_ = 0;
    [[maybe_unused]] uint64_t more_ = 0;
};
static_assert(sizeof(Item) == 0x30);

class Movie {
public:
    constexpr explicit Movie(uint64_t context = 0) : context_(context) {}

    bool variable(const char* name, Item& out) const;
    bool make(const char* className, Item& out, const Item* list = nullptr, uint32_t count = 0) const;
    bool read(const Item& from, const char* name, Item& out) const;
    void set(const Item& on, const char* name, Item value) const;
    void set(const Item& on, const char* name, float v) const { set(on, name, Item(static_cast<double>(v))); }
    void set(const Item& on, const char* name, bool v) const { set(on, name, Item(v)); }
    void set(const Item& on, const char* name, const char* v) const { set(on, name, Item(v)); }

    template <class... Numbers> void call(const Item& on, const char* method, Numbers... numbers) const {
        Item list[sizeof...(numbers) + 1] = {Item(static_cast<double>(numbers))...};
        callWith(on, method, list, sizeof...(numbers));
    }
    void add(const Item& parent, const Item& child) const { give(parent, "addChild", child); }
    // A method that takes one object.
    void give(const Item& on, const char* method, const Item& object) const {
        Item copy = object;
        callWith(on, method, &copy, 1);
    }
    void callWith(const Item& on, const char* method, Item* list, uint32_t count) const;

private:
    uint64_t context_;
};

}
