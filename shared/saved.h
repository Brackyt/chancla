// What stays on the console's disk between two evenings. Our code in the game changes it in place, the loader writes it.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace chancla {

struct Place {
    float x, y, z, heading;
};

// A vehicle with everything that it wears.
struct SavedCar {
    static constexpr uint32_t mostParts = 200;
    uint64_t model; // 0: free
    uint32_t parts;
    uint32_t part[mostParts];
    float dirt;
};

struct Moment {
    uint32_t isUsed, stars;
    Place place;
    int32_t hour, minute;
    uint32_t weather;
    float speed;
    SavedCar car;
};

// Things that were put down, as they stood.
struct SavedThing {
    uint64_t model;
    float x, y, z, pitch, roll, heading;
    uint32_t flags; // 1: stays put, 2: solid
};
struct SavedLook {
    uint64_t model; // 0: free
    uint32_t outfit, unused;
};
// Everything somebody wears, piece by piece: number and style. The body is in there too.
struct SavedDress {
    static constexpr int most = 160;
    uint64_t model; // 0: free
    uint32_t count, outfit; // without pieces: a whole outfit, for this body
    uint64_t piece[most];
};
// How the autopilot drives when it drives "Mine". What each number is: tune in cars.h.
struct SavedTuning {
    static constexpr int most = 24;
    int32_t isUsed, value[most];
};
struct SavedGuns {
    static constexpr int most = 62;
    uint32_t count, inHand; // 0: free
    uint32_t id[most];
};
struct Build {
    static constexpr int most = 100;
    uint32_t count, unused; // 0: free
    SavedThing thing[most];
};

struct Saved {
    static constexpr uint64_t goodMagic = 0x3130304445564153; // SAVED001
    static constexpr int lists = 5, mostStars = 64, mostRecent = 16, moments = 8, cars = 16, options = 64;

    uint64_t magic;
    uint32_t bytes, check; // sum over everything behind these two
    int32_t option[options];
    uint64_t favourite[lists][mostStars]; // 0: free
    uint64_t recent[lists][mostRecent];   // newest first
    Moment moment[moments];
    SavedCar car[cars];
    float record[16];
    uint32_t blocked[8]; // one bit for each power that was at work when the game closed by itself
    static constexpr int lines = 10, lineSize = 96;
    uint32_t problems;                // how many there ever were. The newest is at (problems - 1) % lines
    uint32_t isNews;                  // the game closed by itself, and nobody was told yet
    char problem[lines][lineSize];    // what did not work, each with its code
    char lastLog[lines][lineSize];    // the last lines of the log before the menu ended, oldest first
    // ---- since build 10. The file of an older build ends here, and is taken as it is.
    static constexpr int builds = 6;
    Build build[builds];
    // ---- since build 11
    static constexpr int looks = 6, guns = 4;
    uint64_t moveFavourite[mostStars], moveRecent[mostRecent]; // the sixth list
    SavedLook look[looks];
    SavedGuns gun[guns];
    // ---- since build 13
    static constexpr int dresses = 12, dressesOf13 = 4; // since build 16 there are 12
    uint64_t pieceFavourite[mostStars], pieceRecent[mostRecent]; // the seventh list
    SavedDress dress[dresses];
    // ---- since build 24
    static constexpr int tunings = 3;
    SavedTuning tuning, keptTuning[tunings]; // the one of now, and those that were kept
    // ---- since 1.1.0
    static constexpr int wheelPlaces = 8;
    int32_t wheel[wheelPlaces];  // the quick wheel, from the top and to the right, each as a quick button has it. 0: free
    int32_t isWheelSet, isWheelOff;
    int32_t isUpdateLookOff;     // since 1.2.0, in what was spare before
    int32_t isPanelKnown;        // since 1.3.0: the panel was shown once to somebody who had the list
    float moreRecords[4];        // since 1.3.0, behind the first 16
    static constexpr int moreKeptPlaces = 12;
    int32_t moreKept[moreKeptPlaces]; // since 1.3.0: kept switches for which the options had no room
    int32_t spare[4];

    static uint32_t sumOf(const uint8_t* file, uint32_t size) { // a whole file, from its first byte
        uint32_t s = 2166136261u;
        for (uint32_t i = 16; i < size; i++) s = (s ^ file[i]) * 16777619u;
        return s;
    }
    uint32_t sum(uint32_t size) const { return sumOf(reinterpret_cast<const uint8_t*>(this), size); }
    void seal() { magic = goodMagic, bytes = sizeof(Saved), check = sum(sizeof(Saved)); }
    bool isGood(uint64_t size) const; // as it was read from the disk
    // A later build may keep more behind what this one knows. That part is not touched, and written back with the rest.
    static bool isLonger(const uint8_t* file, uint64_t size) {
        Saved head;
        if (size <= sizeof(Saved) || size > 0xffffffff) return false;
        __builtin_memcpy(&head.magic, file, 16);
        return head.magic == goodMagic && head.bytes == size && head.check == sumOf(file, static_cast<uint32_t>(size));
    }
};
static_assert(offsetof(Saved, build) == 25400 && offsetof(Saved, moveFavourite) == 49448 && offsetof(Saved, pieceFavourite) == 51208, "what older builds wrote has to stay where it is");
inline bool Saved::isGood(uint64_t size) const {
    return magic == goodMagic && (size == sizeof(Saved) || size == offsetof(Saved, wheel) || size == offsetof(Saved, tuning) || size == offsetof(Saved, dress) + dressesOf13 * sizeof(SavedDress) || size == offsetof(Saved, pieceFavourite) || size == offsetof(Saved, moveFavourite) || size == offsetof(Saved, build)) && bytes == size && check == sum(bytes);
}

}
