// Looks whether there is a newer Chancla on GitHub, gets it when the player says so, and changes over to it.
#pragma once
#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "console.h"

namespace chancla {

// "1.2.0", "v1.2.0" or "1.2.0 test 3". A test comes before the version that it is for.
struct Number {
    std::array<uint32_t, 4> part = {};
    auto operator<=>(const Number&) const = default;
    static std::optional<Number> of(std::string_view text);
};

struct Release {
    std::string version; // without the v
    std::string url;
    std::array<uint8_t, 32> sum = {};
};
// Out of payloads.json, which also PS5 Payload Manager reads. Nothing: it makes no sense, or has something in it that is not ours.
std::optional<Release> readList(std::string_view text);

class Updater {
public:
    explicit Updater(Console& console) : console_(console) {}

    // At the start, when no other Chancla runs: an older file was started, and this console has a newer one from an earlier update.
    // True: that one is taking over.
    bool handOver();
    void remember() { source_ = told_ = console_.startedFrom(); } // right after the start, before others are started
    void isWanted(); // this file was started while another one of ours was running
    void begins(); // this file runs, and waits for the game
    void goesIn(); // from here on it can go wrong in the game
    void works();  // the menu is ready in the game
    void turn(Link& link);

private:
    // What was fetched stays on the disk, with a note about it. The new one itself puts it in the place of the older file, once it was
    // ready in the game: until then that older file is what works here. When it is started from there, all of this goes.
    struct Note {
        static constexpr uint64_t goodMagic = 0x3430305457454e43; // CNEWT004
        uint64_t magic;
        char version[16], from[16]; // of the new one, and of the one that it is the update for
        std::array<uint8_t, 32> sum;
        uint32_t starts; // that did not end with a menu that is ready
        uint32_t isGood; // it was ready once
        uint32_t done;   // a bit for each Origin where the older file was replaced
        Origin origin;   // what was known about the older file when it was started
        char path[256];
    };
    static constexpr uint32_t mostStarts = 2;
    enum class Step { Idle, List, Search, File, Loader, Changing, Find, Place }; // the last two: for the older file, by the new one

    std::optional<Note> note();
    std::optional<Note> ownNote(); // when it is about this very version
    void write(const Note& note);
    void forget();
    std::vector<uint8_t> keptFile(const std::array<uint8_t, 32>& sum); // empty when it is not whole
    void look(Link& link);
    void get(Link& link);
    void haveList(Link& link, const Fetched& answer);
    void haveFile(Link& link, std::vector<uint8_t> file, bool isNew);
    void start(Link& link, std::vector<uint8_t> file);
    void addUs(Note& note) const; // which version this file is, and where it came from
    void isPlaced(const Fetched& answer);
    void fail(Link& link, Trouble trouble, const std::string& why);
    void state(Link& link, Update to);

    Console& console_;
    Step step_ = Step::Idle;
    bool isByHand_ = false, hasLooked_ = false;
    uint32_t starts_ = 0; // as the note had it when this file began
    uint64_t readyAt_ = 0, startedAt_ = 0;
    std::optional<Release> release_;
    Source told_, source_; // what was known at the start, and after a search
};

}
