#include "base.h"

#ifdef __x86_64__ // tests on another kind of computer have it in sim/native_guest.cpp
__attribute__((section(".data"))) constinit chancla::Link chancla_link = {}; // in the part of the file that the loader fills
#endif

#ifdef __x86_64__ // tests on another kind of computer have a library with these
// The compiler asks for these by name.
extern "C" {
void* memcpy(void* to, const void* from, size_t n) {
    void* const start = to;
    __asm__ volatile("rep movsb" : "+D"(to), "+S"(from), "+c"(n) : : "memory");
    return start;
}
void* memmove(void* to, const void* from, size_t n) {
    auto* t = static_cast<uint8_t*>(to);
    const auto* f = static_cast<const uint8_t*>(from);
    if (t <= f || t >= f + n) return memcpy(to, from, n);
    while (n--) t[n] = f[n];
    return to;
}
void* memset(void* to, int value, size_t n) {
    void* const start = to;
    __asm__ volatile("rep stosb" : "+D"(to), "+c"(n) : "a"(value) : "memory");
    return start;
}
}

#endif

namespace chancla {

bool isPointer(uint64_t p) {
    const bool isCode = p >= link().codeStart && p < link().codeEnd;
    return p >= 0x10000 && p < 0x900000000000 && p % 8 == 0 && !isCode;
}

int length(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

Text& Text::operator<<(char c) {
    if (at_ < end_) *at_++ = c;
    *at_ = 0;
    return *this;
}

Text& Text::operator<<(const char* s) {
    while (*s) *this << *s++;
    return *this;
}

Text& Text::operator<<(int64_t v) {
    char digits[20];
    int n = 0;
    uint64_t rest = v < 0 ? 0 - static_cast<uint64_t>(v) : static_cast<uint64_t>(v);
    if (v < 0) *this << '-';
    do digits[n++] = static_cast<char>('0' + rest % 10);
    while (rest /= 10);
    while (n) *this << digits[--n];
    return *this;
}

Text& Text::hex(uint64_t v, int digits) {
    int n = 1;
    while (n < 16 && v >> (4 * n)) n++;
    for (n = n > digits ? n : digits; n--;) *this << "0123456789ABCDEF"[v >> (4 * n) & 15];
    return *this;
}

Text& Text::tenths(float v) {
    const auto t = static_cast<int64_t>(v * 10 + (v < 0 ? -0.5f : 0.5f));
    if (t < 0) *this << '-';
    const int64_t a = t < 0 ? -t : t;
    return *this << a / 10 << '.' << a % 10;
}

void report(const char* a, const char* b, int64_t number) {
    Link& l = link();
    const uint32_t place = __atomic_fetch_add(&l.lineNext, 1, __ATOMIC_RELAXED);
    LogLine& line = l.lines[place % Link::lineCount];
    post(line.number, 0u);
    Text text(line.text);
    text << a << b;
    if (number != INT64_MIN) text << number;
    post(line.number, place + 1);
}

}
#ifdef __x86_64__
extern "C" int memcmp(const void* a, const void* b, size_t n) {
    const auto *x = static_cast<const uint8_t*>(a), *y = static_cast<const uint8_t*>(b);
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
#endif
