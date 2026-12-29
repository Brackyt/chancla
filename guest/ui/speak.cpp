// The languages of the menu. The code only knows English; here a text is looked up by its number and exchanged. What is not in
// the list stays as it is. In the lists # stands for a number, which is put back in its place.
#include "menu.h"
#include "words.h"

namespace chancla {

namespace {

struct Language { const words::Word* rows; int count; };
constexpr Language languages[] = {{words::fr, size(words::fr)}};

bool isDigit(char c) { return c >= '0' && c <= '9'; }

}

const char* tr(const char* text) {
    const int which = option::of(option::language) - 1;
    if (which < 0 || which >= size(languages) || !*text) return text;
    uint32_t h = 0;
    bool hasNumber = false;
    const auto step = [&](char c) { h += static_cast<uint8_t>(c), h += h << 10, h ^= h >> 6; };
    for (const char* c = text; *c; c++) {
        if (!isDigit(*c)) step(*c);
        else if (hasNumber = true; !isDigit(c[1])) step('#');
    }
    h += h << 3, h ^= h >> 11, h += h << 15;
    const Language& l = languages[which];
    int from = 0, to = l.count;
    while (from < to) {
        const int middle = (from + to) / 2;
        l.rows[middle].key < h ? from = middle + 1 : to = middle;
    }
    if (from == l.count || l.rows[from].key != h) return text;
    const char* const found = reinterpret_cast<const char*>(words::pool + l.rows[from].place);
    if (!hasNumber) return found;
    // Only the script thread speaks. Some of these are still in use while the next one is made.
    static char rooms[12][128];
    static int next_;
    char* const room = rooms[next_ = (next_ + 1) % size(rooms)];
    Text out(room, sizeof rooms[0]);
    for (const char* c = found; *c; c++) {
        if (*c != '#') {
            out << *c;
            continue;
        }
        while (*text && !isDigit(*text)) text++;
        while (isDigit(*text)) out << *text++;
    }
    return room;
}

}
