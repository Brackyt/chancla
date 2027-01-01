// All that the loader wants from the outside. ps5.cpp does it on a real console, sim/ in a simulated one.
#pragma once
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "fetch.h"

namespace chancla {

struct Range {
    uint64_t start, end;
    int protection; // read 1, write 2, run 4
};

struct Running {
    int pid;
    std::string title;
};

// Memory that the loader has at `here`, and that the game can open by `name`.
struct Shared {
    uint8_t* here = nullptr;
    std::string name;
};

// System calls that kstuff lets the game make for us.
enum class Remote : uint32_t { Close = 6, GetPid = 20, Protect = 74, Lock = 203, Map = 477, OpenShared = 482 };

struct Answer {
    bool isGood;
    uint64_t value; // or the number of the error
};

class Console {
public:
    virtual ~Console() = default;

    virtual std::optional<Running> findGame() = 0;
    virtual bool isAlive(int pid) = 0;
    virtual uint64_t base(int pid) = 0;
    virtual std::vector<Range> map(int pid) = 0;

    // `read` can say yes and still give nonsense. `readSurely` reads twice and compares.
    virtual bool read(int pid, uint64_t from, void* to, size_t size) = 0;
    bool readSurely(int pid, uint64_t from, void* to, size_t size);
    template <class T> std::optional<T> value(int pid, uint64_t from) {
        T v;
        if (!readSurely(pid, from, &v, sizeof v)) return std::nullopt;
        return v;
    }
    // Eight bytes at once, and looks whether they arrived.
    virtual bool write(int pid, uint64_t to, uint64_t value) = 0;
    // This copy of the game hides its code: from now on only the ways that never touch code are used.
    virtual void codeIsHidden(int pid) = 0;
    // Into the game's code, only of a copy that lets its code be read. Within one part of 0x1000 bytes.
    virtual bool writeCode(int pid, uint64_t to, const void* from, size_t size) = 0;
    // Where the game has a function of the system. 0: nowhere.
    virtual uint64_t systemFunction(int pid, const char* name) = 0;

    virtual bool hasKstuff() = 0;
    virtual Answer remote(int pid, Remote call, const uint64_t (&arguments)[6]) = 0;
    virtual Shared share(size_t size) = 0; // with a name of at most 7 letters
    virtual void unname(const Shared& memory) = 0;
    // Lets the game read, write and run a part of its memory. Waits and tries again when it does not work at once.
    virtual bool allowRunning(int pid, uint64_t start, size_t size) = 0;

    // The same for a copy that hides its code, with kstuff: the first part can be read and run, the rest read and written.
    virtual bool allowRunningOnly(int pid, uint64_t start, size_t code) = 0;

    virtual bool takeLock() = 0; // false when another loader of ours is at work
    virtual void askLeave() = 0; // that other one
    // The one file with settings, favourites and all that is kept.
    virtual size_t readSaved(void* to, size_t size) = 0; // how much there was
    virtual bool writeSaved(const void* from, size_t size) = 0;
    virtual void putSavedAside() = 0; // the file that was read cannot be used. It must not be lost
    // Other files of ours, each by its name. What is written is there as a whole or not at all.
    virtual std::vector<uint8_t> readFile(const char* name, size_t most) = 0; // empty when there is none
    virtual bool writeFile(const char* name, const void* from, size_t size) = 0;
    virtual void removeFile(const char* name) = 0;
    // Both go on by themselves, one thing at a time. `fetched` has the answer once, when it is over.
    virtual void startFetching(const Wanted&) {}
    virtual void startGiving(std::vector<uint8_t>) {} // to the program of this console that starts files
    // Where the file is that we are: what can be told at once, and with a search through the folders. And puts a new one in its place.
    virtual Source startedFrom() { return {}; }
    virtual void startSearching(const Source&, const std::string& /* version */, uint32_t /* done */) {} // as in place.h. The answer has the source
    virtual void startStoring(const Source&, const std::string& /* version */, std::vector<uint8_t>) {}
    virtual std::optional<Fetched> fetched() { return Fetched{Trouble::NoNetwork, "no internet in this program", {}}; }
    virtual int fetchedPart() { return 0; } // in percent
    virtual bool wantsLeave() = 0;
    virtual void forgetLeave() = 0;
    virtual uint64_t nowMs() = 0;
    virtual void sleep(int ms) = 0;
    virtual uint64_t cyclesPerMs() = 0;
    virtual uint64_t testClock() { return 0; }
    virtual void log(const std::string& line) = 0;
    virtual void notify(const std::string& text) = 0;
};

std::string hex(uint64_t v);

}
