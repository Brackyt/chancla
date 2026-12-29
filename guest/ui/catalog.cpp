#include "catalog.h"

#include "powers.h"

namespace chancla {

namespace {

using namespace tables;
char query[40];

uint64_t* favourites(const Catalog& c) { return c.store < Saved::lists ? saved().favourite[c.store] : c.store == Saved::lists ? saved().moveFavourite : saved().pieceFavourite; }
uint64_t* recents(const Catalog& c) { return c.store < Saved::lists ? saved().recent[c.store] : c.store == Saved::lists ? saved().moveRecent : saved().pieceRecent; }

bool contains(const char* text, const char* word, int size) {
    for (; *text; text++) {
        int i = 0;
        while (i < size && lower(text[i]) == lower(word[i])) i++;
        if (i == size) return true;
        if (!text[i]) return false;
    }
    return size == 0;
}

// Every word has to be somewhere in the name, the make or the group.
bool matches(const Catalog& c, int row) {
    for (const char* w = query; *w;) {
        while (*w == ' ') w++;
        int n = 0;
        while (w[n] && w[n] != ' ') n++;
        if (n && !contains(c.name(row), w, n) && !contains(c.second(row), w, n) && !contains(pool + c.groups[c.rows[row].group], w, n)) return false;
        w += n;
    }
    return *query != 0;
}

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
    for (int i = 0; i < c.count; i++) n += (way == wayAll || (way == wayGroup && c.rows[i].group == which) || (way == wayMake && c.rows[i].make == which)) && (!c.isShown || c.isShown(i));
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
