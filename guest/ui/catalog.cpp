#include "catalog.h"

#include "powers.h"

namespace chancla {

namespace {

using namespace tables;
char query[40];

uint64_t* favourites(const Catalog& c) { return c.store < Saved::lists ? saved().favourite[c.store] : c.store == Saved::lists ? saved().moveFavourite : saved().pieceFavourite; }
uint64_t* recents(const Catalog& c) { return c.store < Saved::lists ? saved().recent[c.store] : c.store == Saved::lists ? saved().moveRecent : saved().pieceRecent; }

// The next letter, small and without its accent. `text` goes on behind it.
char plain(const char*& text) {
    const char c = *text++;
    if (static_cast<uint8_t>(c) != 0xc3 || !*text) return lower(c);
    static constexpr char base[] = "aaaaaaaceeeeiiiidnooooo/ouuuuyts"; // from A with a grave accent on
    return base[static_cast<uint8_t>(*text++) & 0x1f];
}
bool contains(const char* text, const char* word, int size) {
    if (size == 0) return true;
    while (*text) {
        const char* at = text;
        int i = 0;
        while (i < size && *at && plain(at) == lower(word[i])) i++;
        if (i == size) return true;
        plain(text);
    }
    return false;
}

// Every word has to be somewhere in the name, the make or the group.
bool matches(const Catalog& c, int row) {
    const char* const texts[] = {c.name(row), c.second(row), pool + c.groups[c.rows[row].group]};
    return fitsSearch(texts, size(texts));
}

}

bool fitsSearch(const char* const* texts, int count) {
    bool hasWord = false;
    for (const char* w = query; *w;) {
        while (*w == ' ') w++;
        int n = 0;
        while (w[n] && w[n] != ' ') n++;
        bool isThere = n == 0;
        for (int i = 0; i < count && !isThere; i++) isThere = contains(texts[i], w, n);
        if (!isThere) return false;
        hasWord = hasWord || n > 0, w += n;
    }
    return hasWord;
}

int Catalog::find(uint64_t key) const {
    for (int i = 0; i < count; i++)
        if (rows[i].key == key) return i;
    return -1;
}

void View::fill(const Catalog& c, Way way, int which) {
    count = 0;
    const auto add = [&](int r) { if (r >= 0 && count < most) row[count++] = static_cast<uint16_t>(r); };
    if (way == wayFavourites || way == wayRecent) {
        const uint64_t* keys = way == wayFavourites ? favourites(c) : recents(c);
        const int n = way == wayFavourites ? Saved::mostStars : Saved::mostRecent;
        for (int i = 0; i < n; i++)
            if (keys[i]) add(c.find(keys[i]));
        return;
    }
    for (int i = 0; i < c.count; i++)
        if (way == wayAll || (way == wayGroup && c.rows[i].group == which) || (way == wayMake && c.rows[i].make == which) || (way == waySearch && matches(c, i)))
            if (!c.isShown || c.isShown(i)) add(i);
}

int countOf(const Catalog& c, Way way, int which) {
    int n = 0;
    if (way == wayFavourites || way == wayRecent) {
        const uint64_t* keys = way == wayFavourites ? favourites(c) : recents(c);
        for (int i = 0; i < (way == wayFavourites ? Saved::mostStars : Saved::mostRecent); i++) n += keys[i] != 0;
        return n;
    }
    for (int i = 0; i < c.count; i++) n += (way == wayAll || (way == wayGroup && c.rows[i].group == which) || (way == wayMake && c.rows[i].make == which) || (way == waySearch && matches(c, i))) && (!c.isShown || c.isShown(i));
    return n;
}

bool isFavourite(const Catalog& c, int row) {
    for (int i = 0; i < Saved::mostStars; i++)
        if (favourites(c)[i] == c.rows[row].key) return true;
    return false;
}

bool toggleFavourite(const Catalog& c, int row) {
    uint64_t* const keys = favourites(c);
    const uint64_t key = c.rows[row].key;
    const Saving saving;
    for (int i = 0; i < Saved::mostStars; i++)
        if (keys[i] == key) {
            for (; i + 1 < Saved::mostStars; i++) keys[i] = keys[i + 1];
            keys[Saved::mostStars - 1] = 0;
            return false;
        }
    for (int i = 0; i < Saved::mostStars; i++)
        if (!keys[i]) return keys[i] = key, true;
    return false; // full
}

void remember(const Catalog& c, int row) {
    uint64_t* const keys = recents(c);
    const uint64_t key = c.rows[row].key;
    const Saving saving;
    int i = 0;
    while (i < Saved::mostRecent - 1 && keys[i] != key) i++;
    for (; i > 0; i--) keys[i] = keys[i - 1];
    keys[0] = key;
}

void setSearch(const char* text) { Text(query) << text; }
const char* searched() { return query; }

}
