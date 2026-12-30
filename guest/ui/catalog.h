// The long lists: vehicles, weapons, people, objects, places. By group, by make, all, favourites, the last ones, found.
#pragma once
#include "menu.h"
#include "tables.h"

namespace chancla {

struct Catalog {
    const char* title;
    const tables::Entry* rows;
    int count;
    const uint32_t* groups;
    int groupCount;
    const uint32_t* makes;
    int makeCount;
    Icon icon;
    int store; // place in Saved::favourite and recent
    const char* verb;
    void (*use)(int row);
    bool (*isShown)(int row) = nullptr; // nothing: all of them are

    const char* name(int row) const { return tables::pool + rows[row].name; }
    const char* second(int row) const { return tables::pool + rows[row].second; }
    int find(uint64_t key) const; // -1: none
};

extern const Catalog vehicles, weapons, people, objects, places, moves, garments;

// What of a catalog is shown right now: the numbers of its rows, in order.
class View {
public:
    static constexpr int most = 11000;
    void fill(const Catalog& catalog, Way way, int which);
    int count = 0;
    uint16_t row[most];
};

bool isFavourite(const Catalog& c, int row);
bool toggleFavourite(const Catalog& c, int row); // the new state
void remember(const Catalog& c, int row);
int countOf(const Catalog& c, Way way, int which);
void setSearch(const char* text);
// Every word that was typed is somewhere in these texts. Accents and capitals make no difference.
bool fitsSearch(const char* const* texts, int count);
const char* searched();

}
