// A pretended game, in the memory of the test itself, at the addresses of the real one. The loader's own logic runs
// against it, and the very bytes that go to the console run inside it.
#pragma once
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "console.h"
#include "link.h"
#include "saved.h"
#include "version.h"

namespace sim {

using chancla::Fact;

struct V {
    float x = 0, y = 0, z = 0, w = 0;
};
struct Handle {
    uint64_t low = 0, high = 0;
    bool operator<(const Handle& o) const { return low < o.low; }
    bool operator==(const Handle&) const = default;
};

// The user interface engine: objects with properties, children and drawn figures.
struct Object {
    std::string type;
    std::map<std::string, double> numbers;
    std::map<std::string, std::string> texts;
    std::vector<Object*> children;
    std::vector<double> list; // of an Array or a Matrix
    Object* pen = nullptr;
    struct Figure { std::string path, fill; double alpha; double x, y, w, h; };
    std::vector<Figure> figures;
    std::string defs;
    Figure now = {};
    bool isVisible() const { auto v = numbers.find("visible"); return v == numbers.end() || v->second != 0; }
};

// A movie as the game's renderer has it: a chain of structures.
struct Movie {
    Movie(const char* path, int children);
    alignas(8) uint8_t holder[0x100] = {}, movie[0x100] = {}, definition[0x100] = {}, stage[0x100] = {}, slot[0x10] = {}, rootNode[0x100] = {};
    std::string path;
    Object root;
    std::vector<std::unique_ptr<Object>> objects;
    std::set<const void*> linked; // where the engine believes its objects are kept
    uint64_t at() const { return reinterpret_cast<uint64_t>(holder); }
};

// One thing in the world. The first part lies in memory exactly as the game has it.
struct Shape {
    alignas(16) uint8_t bytes[0x270];
};
struct Entity {
    alignas(16) uint8_t bytes[0x100];
};
constexpr int entitySize = 0x100;

struct Extra {
    V velocity, spin, angles; // pitch, roll, heading
    std::set<uint32_t> holders; // scripts that hold this person
    bool isFrozen = false, hasCollision = true, isKept = false, isInvincible = false, isDead = false, isVisible = true, isAwake = true;
    int freeFrom = 0; // the frame from which it can be moved again after it was held
    int proofs = 0, alpha = 255, health = 80, engine = 0;
    std::map<int, float> scale;
    std::map<int, bool> flags;
    std::set<uint32_t> parts;
    std::array<uint32_t, 3> looks = {}; // the variations it was ordered with
    bool isSolidWhenAttached = false, isFleeing = false, isCalm = false, isDrunk = false, stood = false, hasFallen = false, isBurning = false; // stood: on its tail
    Handle attachedTo, car, driver, crew;
    int bone = -1; // of whom it hangs on
    V offset, turned;
    V goal;
    V driven; // how it moves with somebody else at the wheel
    float pace = 0, jumpLeft = 0, nearEnough = 0;
    int clips = 0, autoMode = 0;
    bool isAuto = false; // the vehicle drives by the game's own autopilot
    uint32_t brawl = 0x1111;
    Handle fights, follows, entering;
    size_t seat = 0; // that they are on their way to
    float climbs = 0; // seconds since they began to get in: the seat is no longer free, and they are not in yet
    bool pullsOut = false; // somebody, because they go through another seat
    std::array<Handle, 3> guests; // beside and behind the driver
    uint32_t side = 0, inHand = 0;
    std::vector<uint64_t> wears; // number, and style above it
};

class World {
public:
    static constexpr uint64_t base = 0x6543c000; // where the game says that it is
#ifdef SIM_NATIVE
    // This computer cannot have anything there. The loader never notices: it only asks the console.
    static constexpr uint64_t memory_ = 0x500000000;
#else
    static constexpr uint64_t memory_ = base;
#endif
    static uint64_t real(uint64_t place) { return place - base + memory_; }
    static constexpr uint64_t dataSize = 0x6660000;
    static constexpr int pid = 77, mostPads = 2, firstSlot[5] = {0, 0, 0, 0, 3000}, slotsEach[5] = {0, 0, 96, 96, 3160}; // the lists of the real game are long
    static constexpr float ground = 10, sea = 5, seaFrom = 4000;

    World();
    void reset();
    uint64_t live(Fact fact) const { return version.live(version.rows[static_cast<int>(fact)], base); }
    template <class T> T& var(Fact fact) { return *reinterpret_cast<T*>(real(live(fact))); }
    void writeTable(bool isThere);
    void restoreCode();

    void frame();              // one frame of the game, on this thread
    void scripts();
    void renders();
    void physics(float dt);
    void fall(Handle h, V& angles, float dt);
    uint32_t readPad(int handle, uint32_t buttons); // what the game gets to see
    uint64_t routineAt(Fact slot);
    void newHud();             // as after a save was loaded
    std::string svg(const std::string& back = "") const;
    std::vector<std::string> shownTexts() const;
    std::string chosenRow() const;
    size_t shownFigures() const;
    size_t rootChildren() const { return hud->root.children.size(); }

    // ---- the world
    Handle make(int kind, uint64_t model, V at, float heading, int origin = 3);
    void destroy(Handle h);
    uint8_t* memory(Handle h) const; // nullptr when it is gone
    V place(Handle h) const;
    void setPlace(Handle h, V at);
    void setAngles(Handle h, V angles);
    Extra& extra(Handle h) { return extras[h]; }
    int count(int kind) const;
    Handle carOf(Handle person) { return extras[person].car; }
    void sit(Handle person, Handle car);
    uint32_t idOf(Handle h) const;
    uint64_t modelOf(Handle h) const;
    Handle hurtBy; // the one who hurt the player, until it is forgotten
    std::vector<Handle> all(int kind) const;

    const chancla::Version& version;
    bool isPlaying = true, isPaused = false;
    int frameCount = 0;
    uint32_t buttons = 0, seenByGame = 0, wasSeen = 0, jumpButton = 0x4000;
    uint8_t stick[6] = {128, 128, 128, 128, 0, 0}, seenStick[6] = {};
    struct { int count = 0, x = 0, y = 0, id = 1; } finger;
    std::unique_ptr<Movie> hud, map;
    Handle player, lucia;
    std::map<Handle, Extra> extras;
    std::set<uint64_t> noModel;
    bool isShaking = false;
    float focus[2] = {60, 80}; // of 80
    float focusMost[2] = {80, 80};
    V eye{};            // where turnCamera() last put it
    void turnCamera(V ahead);
    bool isMetric = true; // the game's own setting
    bool isFocusEndless[2] = {false, false};
    // The scripts' own memory with how fit the two are, as the game has it: the one who is asked for has an object, that has the record.
    struct Fit {
        alignas(16) uint8_t object[0x90] = {}, record[0x80] = {}, list[0x20] = {}, room[0x28 + 8 * 16] = {};
        int& number(uint32_t place) { return *reinterpret_cast<int*>(record + 8 + place); } // of the record
        uint32_t* time(uint32_t kind);
    };
    struct FitMemory { alignas(16) uint8_t before[0x20000] = {}; Fit one[2]; uint8_t after[0x1000] = {}; } fit; // Jason, Lucia
    void makeFit();
    std::map<std::pair<int, int>, int> ranks;     // of a character: id, which
    std::map<int, int> bodyRanks;                 // of the body that stands there
    int switching = 0, switched = 0;              // frames that are left of the camera's way
    std::set<Handle> hasNitro;
    std::map<Handle, float> nitroRoom, nitroLevel;
    bool nitroFits = true;
    int uncovered = 0, redrawn = 0;
    float eyeTurn = 0;
    Handle heldGun; // the thing in the player's hand
    struct Wait { uint32_t mark = 0xe4df46d5; float seconds = 0; uint64_t unused[2] = {}; } waits[3]; // from shot to shot: the usual one, and two for single guns
    bool hasWait = true;
    std::map<uint32_t, uint32_t> gun; // the parts of the gun, by slot
    std::set<uint32_t> gunUsed;
    bool gunRefuses = false;
    int gunLists = 0;
    uint8_t* mind = nullptr; // what the game told the vehicle, for who asks
    // Getting away: the order, the flight, the way along the roads, and the next meters. Each hands its style and speed down.
    int fleeing = 0;
    alignas(16) uint8_t fleeMind[0x100] = {}, fleeTree[0x100] = {}, fleeTask[4][0x300] = {};
    void flee(int style, float speed), fleeFrame();
    int fleeStyle(int which) const;
    float fleeSpeed(int which) const;
    uint32_t running = 0; // the script that is at work: 0 means we have to stand in for one
    // The law: the game never lowers stars when it is asked for fewer, does not go above
    // what it allows right now, and sends police only while they know where the player is.
    int stars = 0, starsNeed = 0, starsAllowed = 5, policeKnow = 0, police = 0;
    int starsBefore = 0;
    void searchFrame();
    static int searchStars(); // the police go by these. At six nobody new comes
    int starsShown(bool isOwn = true); // what a script is told about the search, and shows on the screen. Or about a search for somebody else
    bool mayAttackMe = false; // enemies and zombies; our own people never
    bool starsForbidden = false, searchGoesOn = false, starsOff = false, tellsJumps = true;
    bool chaseEnded = false, crimesForgotten = false, policeCleared = false;
    int scoreMost = 17010; // six stars begin at 17011
    // What the police do for how many stars: a list with conditions, as the game has it. False where it is not known.
    bool hasPoliceList() const;
    void makePoliceList();
    static bool policeCome(int stars);
    static std::pair<int, int> policeNumbers(); // from how many stars on nobody new comes, and up to how many more are asked for
    static std::vector<uint8_t> policeList(); // all of its bytes
    static void dropPoliceUnits(); // the game gives up a part of it
    // The ramps. Whether the real game does any of this is not known: here it shows that our own part does what it should.
    bool rampsAreTurned = false, rampsHaveNoShape = false, fleeingWorks = true, walkingWorks = true, limpWorks = true, followingWorks = true, combatWorks = true, chaseWorks = true, autopilotWorks = true, meleeWorks = false;
    bool hasOwnBonnet = false, hasKit = false, hasNoStrikes = false, isVaultOpen = false;
    alignas(16) uint8_t vaultLocks[16] = {};
    std::set<int> limits, stubborn; // of the place where the player is, and those that no switch lifts
    bool limitsOff = false;
    alignas(16) float sheet[32] = {}, box[12] = {};
    std::set<std::pair<Handle, Handle>> passes;
    std::set<Handle> pushed; // who got a speed from us
    bool rampAt(V at, float& height, Handle& which) const;
    bool isOnline = false, isOnlineAlways = false;
    float wallAt = 1e9f, wallTop = 0; // one across the way north
    std::set<int> blips;
    // A door or a gate that the game knows as one: its lock, and the side that it opens to.
    struct Gate { Handle thing; bool isLocked = true, isOpen = false; int side = 1; alignas(16) uint8_t part[0x80] = {}, state[0x110] = {}; };
    std::map<uint64_t, Gate> gates; // by its key
    static constexpr uint32_t jasonRecord = 0x11110001, luciaRecord = 0x11110002; // made up
    struct Profile { float number = 0; int stage = 0; };
    struct Told { uint32_t who, deed; int before, after, stage; };
    std::vector<Told> told; // what the game showed of it
    uint8_t otherDeeds[0x1d0], allDeeds[2][0x1d0];
    void makeDeeds(), doDeed(uint32_t who, uint32_t deed);
    std::map<uint32_t, Profile> profiles = {{jasonRecord, {}}, {luciaRecord, {}}}; // filed under another code than `character`
    uint32_t character = 0x072b3ff4; // Jason
    std::optional<V> waypoint; // set by us
    bool vestHasPlates = true;
    bool hasBackSeats = true, hasBackDoors = true, alwaysPullsOut = false;
    int pulledOut = 0; // how often somebody went for a seat through another one
    bool knowsVariations = true;
    bool enterWorks = false; // whoever gets to a vehicle sits down in it
    std::set<Handle> letGo;  // people whom the game may take away again
    int blipLast = 40;
    int freesAfter = 0; // frames until something that was held can be moved. Not known of the real game
    int refuseObjects = 0, leansOnHeld = 0; // frames in which a falling vehicle hung on one that was held
    std::vector<std::string> broken; // rules of the game that were broken
    std::map<Fact, int> calls;
    std::map<Fact, std::vector<uint64_t>> last;
    uint64_t guestStart = 0, guestEnd = 0;
    bool reenters = true, isInScene = false;
    float gameSpeed = 1;
    std::atomic<int> originalLocks{0}, originalScripts{0}, originalRenders{0}, originalPads{0};
    struct Draft { bool isTaken = false; std::vector<uint64_t> pieces; uint64_t id = 0; };
    std::array<Draft, 192> drafts;
    static uint32_t slotOfPiece(uint32_t id);
    std::map<uint64_t, int> askedModels, askedOutfits, askedPictures;
    int pictures = 0, spritesShown = 0;
    std::vector<std::array<float, 4>> spritePlaces;
    uint64_t* threadSlot = nullptr;
    std::map<uint32_t, uint64_t> idAt; // where each native carries its id
    std::string typed; // what comes out of the keyboard, next time

private:
    void stub(uint64_t address, const void* function, uint32_t number = 0);
    struct Pending { int frame, kind; uint64_t model; V at; float heading; Handle handle; std::array<uint32_t, 3> looks = {}; };

public:
    std::vector<Pending> pending;
};

World& world();

// Memory that is in two places, once for the loader and once for the game.
class SimConsole final : public chancla::Console {
public:
    SimConsole();
    ~SimConsole() override;

    enum class Fault { None, Refuse, GameDies };
    // Something goes wrong at the operation with this number.
    void breakAt(int operation, Fault fault) { faultAt_ = operation, fault_ = fault; }
    void at(uint64_t ms, std::function<void()> what) { events_[ms].push_back(std::move(what)); }
    void die() { isDead = true; }
    // Another console on the same game, as when a second file is sent.
    void takeOver(const SimConsole& before) { now = before.now; }

    std::optional<chancla::Running> findGame() override;
    bool isAlive(int pid) override;
    uint64_t base(int pid) override;
    std::vector<chancla::Range> map(int pid) override;
    bool read(int pid, uint64_t from, void* to, size_t size) override;
    bool write(int pid, uint64_t to, uint64_t value) override;
    void codeIsHidden(int) override { toldHidden = true; }
    bool toldHidden = false;
    bool writeCode(int pid, uint64_t to, const void* from, size_t size) override;
    uint64_t systemFunction(int pid, const char* name) override;
    bool hasKstuff() override { return step() && kstuff; }
    chancla::Answer remote(int pid, chancla::Remote call, const uint64_t (&arguments)[6]) override;
    chancla::Shared share(size_t size) override;
    void unname(const chancla::Shared&) override { named = false; }
    bool allowRunning(int pid, uint64_t start, size_t size) override;
    bool allowRunningOnly(int pid, uint64_t start, size_t code) override;
    bool takeLock() override { return !isLocked; }
    void askLeave() override { askedOther++; }
    size_t readSaved(void* to, size_t size) override;
    bool writeSaved(const void* from, size_t size) override;
    void putSavedAside() override { aside = disk ? *disk : std::vector<uint8_t>(); }
    std::vector<uint8_t> aside;
    std::vector<uint8_t> readFile(const char* name, size_t most) override;
    bool writeFile(const char* name, const void* from, size_t size) override;
    void removeFile(const char* name) override { files.erase(name); }
    void startFetching(const chancla::Wanted& wanted) override;
    void startGiving(std::vector<uint8_t> file) override;
    chancla::Source startedFrom() override { return source; }
    void startSearching(const chancla::Source& from, const std::string& version, uint32_t done) override {
        searched.push_back(version + " " + std::to_string(done)), busyUntil = now + 200;
        underway = chancla::Fetched{chancla::Trouble::None, "searched", {}, from.origin == chancla::Origin::Unknown || done & 1u << static_cast<uint32_t>(from.origin) ? found : from};
    }
    std::vector<std::string> searched;
    void startStoring(const chancla::Source& source, const std::string& version, std::vector<uint8_t> file) override;
    chancla::Source source, found; // told at the start, and only by a search
    std::function<chancla::Fetched(const chancla::Source&, const std::string& version, const std::vector<uint8_t>&)> store;
    std::optional<chancla::Fetched> fetched() override;
    int fetchedPart() override { return busyUntil > now ? static_cast<int>(100 - (busyUntil - now) * 100 / internetTakes) : 100; }
    // The internet, and the program that starts files. Each answers after a while. Without them nothing answers.
    std::function<chancla::Fetched(const chancla::Wanted&)> internet;
    std::function<chancla::Fetched(const std::vector<uint8_t>&)> loader;
    uint64_t internetTakes = 1500, busyUntil = 0;
    std::vector<chancla::Wanted> wanted;
    std::map<std::string, std::vector<uint8_t>> files;
    bool diskIsFull = false;
    std::optional<chancla::Fetched> underway;
    bool wantsLeave() override { return leaveAsked; }
    void forgetLeave() override { leaveAsked = false; }
    uint64_t nowMs() override { return now; }
    void sleep(int ms) override;
    uint64_t cyclesPerMs() override { return 1000000; }
    uint64_t testClock() override { return reinterpret_cast<uint64_t>(&now); }
    void log(const std::string& line) override { lines.push_back(line); }
    void notify(const std::string& text) override { notices.push_back(text); }

    bool logHas(const std::string& text) const;
    bool noticeHas(const std::string& text) const;

    alignas(16) uint64_t now = 1000;
    uint64_t threadSlot = 0; // right behind the clock: the game's variable of the thread
    bool isStarted = true, isDead = false, kstuff = true, isLocked = false, leaveAsked = false, named = false, runsFrames = true;
    uint64_t codeSize;
    bool isHidden = false, runAllowed = true, gameMaps = true, codeWritable = true;
    int writes = 0, writesWhenDead = 0, operations = 0, askedOther = 0;
    std::string title = "PPSA38500";
    std::vector<std::string> lines, notices;
    std::vector<uint8_t>* disk = nullptr;

    bool openForGame(uint64_t place, size_t size);
    uint64_t systemCall(uint64_t function, const char* name, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f);
    void tell(uint64_t place, uint64_t value);
    uint64_t realOurs(uint64_t place, size_t size) const; // memory of ours that the game has there
    static const std::vector<uint8_t>* guestFile;
    chancla::Link& linkForTests(uint32_t at) const { return *reinterpret_cast<chancla::Link*>(mine_ + at); }
    static SimConsole* current;

private:
    bool step();
    int faultAt_ = -1;
    Fault fault_ = Fault::None;
    std::map<uint64_t, std::vector<std::function<void()>>> events_;
    uint64_t mine_ = 0, games_ = 0;
    size_t size_ = 0;
    int protection_ = 3;
    size_t codeOnly_ = 0; // the first part of our memory, when it can be run and not written
    std::string name_;
};

}
