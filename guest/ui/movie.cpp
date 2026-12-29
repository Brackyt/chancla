#include "movie.h"

#include "native.h"

namespace chancla {

// Each of them answers "yes" with any number but 0 in the low byte. Never declare that as bool.
using Yes = uint8_t;


bool Movie::variable(const char* name, Item& out) const {
    out.forget();
    using F = Yes(uint64_t, Item*, const char*, uint64_t, uint64_t, uint64_t);
    return routine<F>(Fact::UiVariable)(context_, &out, name, 0, 0, 0) != 0 && out.isObject();
}

bool Movie::make(const char* className, Item& out, const Item* list, uint32_t count) const {
    out.forget();
    using F = Yes(uint64_t, Item*, const char*, const Item*, uint64_t, uint64_t);
    return routine<F>(Fact::UiNew)(context_, &out, className, count ? list : nullptr, count, 0) != 0 && out.isObject();
}

bool Movie::read(const Item& from, const char* name, Item& out) const {
    out.forget();
    using F = Yes(uint64_t, uint64_t, const char*, Item*, uint64_t, uint64_t);
    return routine<F>(Fact::UiGet)(context_, from.object(), name, &out, 0, 0) != 0 && out.isObject();
}

void Movie::set(const Item& on, const char* name, Item value) const {
    using F = Yes(uint64_t, uint64_t, const char*, Item*, uint64_t, uint64_t);
    routine<F>(Fact::UiSet)(context_, on.object(), name, &value, 0, 0);
}

void Movie::callWith(const Item& on, const char* method, Item* list, uint32_t count) const {
    using F = Yes(uint64_t, uint64_t, Item*, const char*, Item*, uint64_t);
    routine<F>(Fact::UiCall)(context_, on.object(), nullptr, method, count ? list : nullptr, count);
}

}
