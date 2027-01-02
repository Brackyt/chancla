#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <set>
#include <thread>

#include "../guest/play/bowling.h"
#include "pages.h"
#include "link.h"
#include "tables.h"
#include "rooms.h"
#include "session.h"
#include "sha256.h"
#include "world.h"

using namespace sim;
using chancla::Outcome;

namespace {

std::vector<uint8_t> guest;
int failures, checks;
const char* current;
bool check(bool isGood, int line, const char* what) {
    checks++;
    if (!isGood) failures++, printf("  %s, line %d: %s\n", current, line, what);
    return isGood;
}
#define CHECK(what) check(static_cast<bool>(what), __LINE__, #what)

constexpr uint32_t l3 = 0x2, up = 0x10, right = 0x20, down = 0x40, left = 0x80, l2 = 0x100, r2 = 0x200, r1 = 0x800, circle = 0x2000, cross = 0x4000, square = 0x8000;
uint64_t places[5];

uint64_t callBytes() { return *reinterpret_cast<uint64_t*>(World::real((world().live(Fact::FrameCall) + 1) & ~7ull)); }
uint64_t lawBytes() { return world().live(Fact::LawAnswer) ? *reinterpret_cast<uint64_t*>(World::real((world().live(Fact::LawAnswer) + 1) & ~7ull)) : 0; }
void remember() { places[4] = lawBytes(), places[0] = world().var<uint64_t>(Fact::ScriptSlot), places[1] = world().var<uint64_t>(Fact::RenderSlot), places[2] = world().var<uint64_t>(Fact::PadSlot), places[3] = callBytes(); }
bool roomIsEmpty() {
    const auto* room = reinterpret_cast<uint8_t*>(World::real(world().version.live(world().version.room, World::base)));
    return std::all_of(room, room + 0x400, [](uint8_t b) { return b == 0; });
}
bool isUntouched() {
    return places[0] == world().var<uint64_t>(Fact::ScriptSlot) && places[1] == world().var<uint64_t>(Fact::RenderSlot) && places[2] == world().var<uint64_t>(Fact::PadSlot) && places[3] == callBytes() && places[4] == lawBytes() &&
           roomIsEmpty();
}

struct Run {
    SimConsole console;
    Outcome outcome = Outcome::NoGame;
    std::vector<uint8_t> disk;

    // The panel, as its chosen row can be read off the screen. The usual controls, unless `padOnly`.
    static constexpr int deck = 0, list = 1, panel = 2;
    explicit Run(int look = panel, bool padOnly = false) {
        world().reset();
        remember();
        console.codeSize = world().version.codeSize;
        console.disk = &disk;
        chancla::Saved s = {};
        s.magic = chancla::Saved::goodMagic, s.bytes = sizeof s;
        s.option[16] = s.isPanelKnown = 1; // is set up
        s.option[17] = padOnly, s.option[18] = padOnly, s.option[0] = look, s.option[5] = 1, s.option[7] = s.option[8] = 1, s.option[13] = s.option[14] = s.option[15] = 1;
        s.seal();
        disk.assign(reinterpret_cast<uint8_t*>(&s), reinterpret_cast<uint8_t*>(&s) + sizeof s);
    }
    chancla::Saved kept() const {
        chancla::Saved s = {};
        if (disk.size() == sizeof s) std::memcpy(&s, disk.data(), sizeof s);
        return s;
    }
    void go() { outcome = chancla::Session(console, guest).run(); }
    bool rulesKept() {
        for (const auto& b : world().broken) printf("  %s: broken rule: %s\n", current, b.c_str());
        return world().broken.empty();
    }
    bool isClean() { return rulesKept() && isUntouched() && !console.named && world().rootChildren() == 0; }
    // Runs `what` once the menu is ready, then takes everything out.
    void play(const std::function<void()>& what, uint64_t when = ready) {
        console.at(when, [&, what] {
            CHECK(console.noticeHas("Ready"));
            what();
            CHECK(rulesKept());
            console.leaveAsked = true;
        });
        go();
        CHECK(outcome == Outcome::Left);
        CHECK(isClean());
    }
    static constexpr uint64_t ready = 9000;

    void frames(int n) {
        for (int i = 0; i < n; i++) console.now += 16, world().frame();
    }
    void press(uint32_t buttons, int hold = 3) {
        world().buttons = buttons;
        frames(hold);
        world().buttons = 0;
        frames(3);
    }
    void open() {
        if (kept().option[18] == 1) return press(down), press(down), frames(20);
        world().buttons = r1;
        frames(2);
        press(r1 | down), frames(20);
    }
    bool shownNothing() { return world().shownFigures() == 0; }
    bool shows(const std::string& text) {
        const auto all = world().shownTexts();
        return std::ranges::any_of(all, [&](const std::string& t) { return t.find(text) != std::string::npos; });
    }
    // In the panel: goes to a row by its name.
    bool find(const std::string& name) {
        frames(25);
        for (int i = 0; i < 120; i++) {
            if (world().chosenRow() == name) return true;
            press(down, 2);
            frames(14);
        }
        printf("  %s: no row %s, at %s\n", current, name.c_str(), world().chosenRow().c_str());
        return CHECK(false);
    }
    bool to(std::initializer_list<const char*> names) {
        for (const char* n : names) {
            if (!find(n)) return false;
            press(cross);
            frames(25);
        }
        return true;
    }
    // From wherever the cursor is: up to the first level, and then this way.
    bool go(std::initializer_list<const char*> names) {
        static const std::set<std::string> first = {"Toys", "Chaos", "Games and jobs", "Me", "Spawn a vehicle", "My vehicle", "Weapons", "People", "Travel", "World and time", "Camera", "Settings"};
        if (world().shownFigures() == 0) open();
        for (int i = 0; i < 9 && !(shows("/ 12") && first.contains(world().chosenRow())); i++) back();
        return to(names);
    }
    void back(int times = 1) { while (times--) press(circle), frames(20); }
    // A value: into it, so many steps, out again.
    void set(const char* name, int steps) {
        if (!find(name)) return;
        for (int i = 0; i < std::abs(steps); i++) press(steps > 0 ? right : left, 2);
    }
    Extra& me() { return world().extra(world().player); }
    Handle drive(float speed = 0, V at = {100, 200, World::ground + 0.6f}) {
        const Handle car = world().make(2, 0x1111111111111111, at, 0, 5);
        world().sit(world().player, car);
        world().extra(car).velocity = {0, speed, 0};
        return car;
    }
    Handle traffic(float x, float y, float speed = 0) {
        const Handle car = world().make(2, 0x2222222222222222, {x, y, World::ground + 0.6f}, 0, 3);
        world().extra(car).velocity = {0, speed, 0};
        return car;
    }
};

void lookTo(float x, float y, float z) {
    const float s = std::sqrt(x * x + y * y + z * z);
    float* const a = &world().var<float>(Fact::CameraAhead);
    a[0] = x / s, a[1] = y / s, a[2] = z / s;
}

// ---------------------------------------------------------------- the way in and out

void waysIn() {
    {
        Run r;
        r.play([&] {
            CHECK(r.console.logHas("place: by the game's own thread") && !r.console.logHas("kstuff"));
            CHECK(callBytes() != places[3] && roomIsEmpty() && !r.console.logHas("hook: refused"));
            CHECK(world().var<uint64_t>(Fact::ScriptSlot) == places[0]); // not needed, not touched
            CHECK(world().shownFigures() == 0);
        });
        for (const char* step : {"our code is passed through: good", "it counts frames: good", "it draws: good", "it reads the controller: good", "the menu runs: good"}) CHECK(r.console.logHas(step));
        CHECK(r.console.logHas(world().version.name == std::string("01.002.001") ? "318 of 318" : "319 of 319"));
        r.frames(30); // life goes on without us
        CHECK(r.isClean());
    }
    {
        Run r; // the game does not want to: kstuff does it
        r.console.gameMaps = false;
        r.play([&] { CHECK(r.console.logHas("Now with kstuff") && roomIsEmpty()); }, 16000);
    }
    {
        Run r; // a repacked copy that has a jump of its own there: frames from the script slot
        const uint64_t call = world().live(Fact::FrameCall), jump = world().version.live(0x92cb900, World::base);
        const auto far = [](uint64_t to, uint64_t from) { return static_cast<int32_t>(static_cast<int64_t>(to - from)); };
        const int32_t there = far(jump, call + 5), on = far(world().live(Fact::LockTake), jump + 5);
        std::memcpy(reinterpret_cast<void*>(World::real(call + 1)), &there, 4);
        *reinterpret_cast<uint8_t*>(World::real(jump)) = 0xe9, std::memcpy(reinterpret_cast<void*>(World::real(jump + 1)), &on, 4);
        remember();
        r.play([&] { CHECK(world().var<uint64_t>(Fact::ScriptSlot) != places[0] && callBytes() == places[3]); });
    }
    {
        Run r; // neither way
        r.console.gameMaps = r.console.kstuff = false;
        r.go();
        CHECK(r.outcome == Outcome::NotPlaced && r.isClean() && r.console.noticeHas("Everything is as it was"));
    }
    {
        Run r;
        r.console.runAllowed = false;
        r.go();
        CHECK(r.outcome == Outcome::NotPlaced && r.isClean());
    }
}

void refusals() {
    const auto refused = [](const char* notice, Outcome expected, auto prepare) {
        Run r;
        prepare(r);
        remember();
        r.go();
        if (!CHECK(r.outcome == expected && r.console.writes == 0 && r.isClean() && r.console.noticeHas(notice)))
            printf("    wanted \"%s\", got %d \"%s\"\n", notice, static_cast<int>(r.outcome), r.console.notices.back().c_str());
    };
    const auto poke = [](uint64_t at, auto value) { std::memcpy(reinterpret_cast<void*>(World::real(at)), &value, sizeof value); };
    refused("new to Chancla", Outcome::Refused, [](Run& r) { r.console.codeSize -= 0x4000; });
    refused("not where it should be", Outcome::Refused, [&](Run&) { poke(world().idAt[static_cast<uint32_t>(Fact::FrameCount)], uint64_t{0}); });
    refused("not where it should be", Outcome::Refused, [](Run&) { world().writeTable(false); });
    refused("not where it should be", Outcome::Refused, [&](Run&) { poke(world().live(Fact::RenderSlot), World::base + 0x1230); });
    refused("not where it should be", Outcome::Refused, [&](Run&) { poke(world().version.live(world().version.rows[static_cast<int>(Fact::PadSlot)].extra, World::base), uint16_t{0x15ff}); });
    refused("Another menu", Outcome::Refused, [&](Run&) { poke(world().live(Fact::ScriptSlot), uint64_t{0x880001000}); });
    refused("does not look as expected", Outcome::Refused, [&](Run& r) { poke(world().live(Fact::PadSlot), uint64_t{0}), r.console.runsFrames = false; });
    refused("did not start", Outcome::NoGame, [](Run& r) { r.console.isStarted = false; });
    refused("Story mode did not start", Outcome::NoStory, [](Run&) { world().var<int32_t>(Fact::Loading) = 2; });
    refused("Story mode did not start", Outcome::NoStory, [](Run& r) { r.console.runsFrames = false; });
}

// An option that is not where it should be is only greyed out.
void missingOption() {
    Run r;
    std::memset(reinterpret_cast<void*>(World::real(world().idAt[static_cast<uint32_t>(Fact::WeatherSet)])), 0, 8);
    r.play([&] {
        CHECK(r.console.noticeHas("1 options are off"));
        r.open();
        r.go({"World and time", "Sky and sea"});
        r.find("Weather");
        r.press(right);
        r.frames(5);
        CHECK(r.shows("not in this version of the game") && world().calls[Fact::WeatherSet] == 0);
    });
}

void damagedFile() {
    Run r;
    std::vector<uint8_t> half(guest.begin(), guest.begin() + static_cast<long>(guest.size() / 2));
    CHECK(chancla::Session(r.console, half).run() == Outcome::NotPlaced && r.console.writes == 0);
}

void sentBeforeTheGame() {
    Run r;
    r.console.isStarted = false;
    world().var<uint64_t>(Fact::PlayerPointer) = 0;
    world().var<int32_t>(Fact::Loading) = 2;
    world().isPaused = true;
    r.console.at(20000, [&] { r.console.isStarted = true; });
    r.console.at(30000, [&] { r.console.isStarted = false; }); // closes while it starts
    r.console.at(40000, [&] { r.console.isStarted = true; });
    r.console.at(70000, [&] { world().var<int32_t>(Fact::Loading) = 0; });
    r.console.at(75000, [&] { CHECK(r.console.writes == 0), world().var<uint64_t>(Fact::PlayerPointer) = 0x7000, world().isPaused = false; });
    r.console.at(95000, [&] { CHECK(r.console.noticeHas("Ready")), r.console.leaveAsked = true; });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean() && r.console.logHas("waiting for the next start"));
}

// Paused right in the middle of loading: it waits, and goes on.
void pausedWhileLoading() {
    Run r;
    r.console.at(2600, [&] { world().isPaused = true; });
    r.console.at(40000, [&] { world().isPaused = false; });
    r.console.at(60000, [&] { CHECK(r.console.noticeHas("Ready")), r.console.leaveAsked = true; });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean());
    Run q; // and when nobody comes back, it goes out by itself
    q.console.at(2600, [&] { world().isPaused = true; });
    q.go();
    CHECK((q.outcome == Outcome::StepFailed || q.outcome == Outcome::NotPlaced) && q.rulesKept() && isUntouched());
}

void hudIsMissing() {
    Run r;
    world().hud->path = "MovieView \"memory:$8041e300000,1,0:str:00048\"";
    std::memcpy(world().hud->definition + 0x68, &(const char*&)*new const char*(world().hud->path.c_str()), 8);
    r.go();
    CHECK(r.outcome == Outcome::StepFailed && r.isClean() && r.console.noticeHas("the HUD was not found"));
}

// A second file while the first one is at work: the first undoes everything and makes room, the second goes in.
void replacing() {
    Run r;
    std::vector<uint8_t> disk = r.disk;
    r.console.at(Run::ready, [&] {
        r.open();
        r.to({"Me", "God mode"});
        CHECK(r.me().isInvincible);
        r.console.leaveAsked = true; // what the second file asks for
    });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean() && !r.me().isInvincible);
    SimConsole next;
    next.codeSize = world().version.codeSize, next.now = r.console.now, next.isLocked = true, next.disk = &disk;
    // The lock is free a moment later.
    struct Opens { SimConsole& c; } opens{next};
    next.at(next.now + 1500, [&] { opens.c.isLocked = false; });
    next.at(next.now + 14000, [&] { CHECK(next.noticeHas("Ready")), next.leaveAsked = true; });
    if (const Outcome o = chancla::Session(next, guest).run(); !CHECK(o == Outcome::Left))
        for (const auto& l : next.lines) printf("    %s\n", l.c_str());
    CHECK(next.askedOther == 1 && r.isClean() && next.logHas("made room"));
}

// The loader of the first one is gone, but its code is still in the game.
void replacingAnOrphan() {
    Run r;
    r.console.at(Run::ready, [&] {
        r.open();
        r.to({"Me", "God mode"});
        CHECK(r.me().isInvincible);
        SimConsole* const old = &r.console;
        SimConsole next;
        next.codeSize = world().version.codeSize, next.now = old->now;
        // The first console's clock is the one that the old code reads.
        world().threadSlot = &old->threadSlot;
        std::vector<uint8_t> disk;
        next.disk = &disk;
        const auto keepUp = [&] { old->now = next.now; };
        for (int i = 0; i < 20000; i++) next.at(next.now + 16 * static_cast<uint64_t>(i), keepUp);
        next.at(next.now + 4000, [&] { world().threadSlot = &next.threadSlot; });
        next.at(next.now + 16000, [&] { CHECK(next.noticeHas("Ready") && !r.me().isInvincible), next.leaveAsked = true; });
        const Outcome o = chancla::Session(next, guest).run();
        CHECK(o == Outcome::Left && next.logHas("the old build is out") && isUntouched());
        SimConsole::current = old, world().threadSlot = &old->threadSlot;
        r.console.leaveAsked = true;
    });
    r.go();
    CHECK(r.rulesKept() && isUntouched());
}

void anotherToolComesAfterUs() {
    Run r;
    static uint64_t ours;
    static int calls;
    calls = 0;
    r.console.at(Run::ready, [&] {
        uint64_t& slot = world().var<uint64_t>(Fact::RenderSlot);
        ours = slot;
        slot = reinterpret_cast<uint64_t>(+[](uint64_t holder) { return calls++, reinterpret_cast<uint64_t (*)(uint64_t)>(original(ours))(holder); });
        r.console.leaveAsked = true;
    });
    r.go();
    CHECK(r.outcome == Outcome::HalfLeft && r.console.noticeHas("close the game"));
    CHECK(world().var<uint64_t>(Fact::RenderSlot) != places[1] && callBytes() == places[3]);
    r.frames(10); // our code only passes the calls on
    CHECK(world().broken.empty() && calls > 10 && world().shownFigures() == 0);
}

// Everything that can go wrong at any single moment on the way in and out.
void breaksAnywhere(int part, int parts) {
    int tried = 0;
    for (const auto fault : {SimConsole::Fault::Refuse, SimConsole::Fault::GameDies}) {
        int total = 0;
        {
            Run r;
            r.console.at(8000, [&] { r.console.leaveAsked = true; });
            r.go();
            total = r.console.operations;
        }
        // The reading of all natives is the same thing many times over.
        for (int i = part; i < total; i += (i > 60 && i < total - 700 ? 9 : 1) * parts, tried++) {
            Run r;
            r.console.breakAt(i, fault);
            r.console.at(8000, [&] { r.console.leaveAsked = true; });
            r.go();
            const bool isDead = r.console.isDead;
            bool good = r.console.writesWhenDead == 0 && world().broken.empty();
            if (!isDead) good = good && (isUntouched() || r.outcome == Outcome::HalfLeft || r.console.noticeHas("close the game"));
            if (isDead) good = good && (r.outcome == Outcome::GameClosed || r.outcome == Outcome::NoGame || r.outcome == Outcome::Left || r.outcome == Outcome::Refused);
            if (!CHECK(good)) {
                for (const auto& b : world().broken) printf("    %s\n", b.c_str());
                printf("    fault %d at %d of %d: outcome %d, last: %s\n", static_cast<int>(fault), i, total, static_cast<int>(r.outcome), r.console.lines.back().c_str());
                return;
            }
        }
    }
    printf("  broke it at %d different moments\n", tried);
}

void manyThreads() {
    Run r;
    world().reenters = false;
    r.console.at(Run::ready, [&] {
        r.open();
        std::atomic<bool> stop{false};
        std::vector<std::thread> threads;
        r.console.runsFrames = false;
        world().running = 5;
        threads.emplace_back([&] { while (!stop) world().renders(); });
        threads.emplace_back([&, n = 0u]() mutable { while (!stop) world().readPad(1, n++ % 50 < 5 ? right : n % 70 < 5 ? up : 0); });
        for (int i = 0; i < 1500; i++) {
            __atomic_fetch_add(&world().frameCount, 1, __ATOMIC_SEQ_CST);
            __atomic_fetch_add(&r.console.now, 16, __ATOMIC_SEQ_CST);
            world().scripts();
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        stop = true;
        for (auto& t : threads) t.join();
        world().running = 0;
        r.console.runsFrames = true;
        r.console.leaveAsked = true;
    });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean());
}

// ---------------------------------------------------------------- the menu

void padOnlyControls() {
    Run r(Run::deck, true);
    r.play([&] {
        for (const uint32_t b : {cross, circle, square, r1, l2 | r2, up, left, right}) {
            world().buttons = b;
            r.frames(2);
            CHECK(world().seenByGame == b); // closed: every button is the game's
            r.press(0);
            r.frames(30);
        }
        r.press(down);
        CHECK(world().shownFigures() == 0);
        r.frames(60);
        // Two taps: the game sees the first and never the second.
        world().buttons = down;
        r.frames(2);
        CHECK(world().seenByGame == down);
        world().buttons = 0;
        r.frames(4);
        world().buttons = down;
        for (int i = 0; i < 4; i++) r.frames(1), CHECK(world().seenByGame == 0);
        world().buttons = 0;
        r.frames(30);
        CHECK(world().shownFigures() > 10 && r.shows("TOYS") && r.shows("RAMP CAR"));
        // Open: only the D-pad is ours. Driving, aiming, shooting and looking go on.
        world().buttons = r2 | cross | l2 | square | r1 | up;
        world().stick[0] = 10, world().stick[2] = 200;
        r.frames(3);
        CHECK(world().seenByGame == (r2 | cross | l2 | square | r1));
        CHECK(world().seenStick[0] == 10 && world().seenStick[2] == 200 && world().seenStick[5] == 255);
        world().buttons = 0, world().stick[0] = world().stick[2] = 128;
        r.frames(20);
        CHECK(r.shows("Unfolds") || r.shows("grows a ramp"));
        r.press(up); // into the ramp page
        r.frames(30);
        CHECK(r.shows("ANGLE") && r.shows("1 / 9"));
        r.press(right), r.press(right), r.frames(20);
        r.press(right);
        r.frames(20);
        CHECK(r.shows("4 / 9"));
        r.press(up), r.press(right), r.press(right);
        CHECK(r.shows("40 %"));
        r.press(down);
        r.press(right);
        r.frames(20);
        CHECK(r.shows("5 / 9"));
        // Held: closes from anywhere, and the game does not see the end of it.
        world().buttons = down;
        for (int i = 0; i < 60; i++) r.frames(1), CHECK(world().seenByGame == 0);
        world().buttons = 0;
        r.frames(60);
        CHECK(world().shownFigures() == 0);
        world().buttons = down;
        r.frames(2);
        CHECK(world().seenByGame == down);
        r.press(0);
    });
}

void usualControls() {
    Run r;
    r.play([&] {
        for (const uint32_t b : {cross, circle, square, r1, l2 | r2, up, down, left, right}) {
            world().buttons = b;
            r.frames(2);
            CHECK(world().seenByGame == b); // closed: every button is the game's
            r.press(0), r.frames(30);
        }
        r.open();
        CHECK(r.shows("1 / 12") && r.shows("Select") && r.shows("Close"));
        // Walking, driving, aiming, shooting and looking go on. Only what the menu uses is hidden.
        world().buttons = r2 | l2 | square | r1 | 0x400 | 0x1000 | cross | circle | right;
        world().stick[0] = 10, world().stick[2] = 200;
        r.frames(1);
        CHECK(world().seenByGame == (r2 | l2 | square | r1 | 0x400 | 0x1000));
        CHECK(world().seenStick[0] == 10 && world().seenStick[2] == 200 && world().seenStick[5] == 255);
        world().buttons = 0, world().stick[0] = world().stick[2] = 128;
        r.frames(60);
        if (world().shownFigures() == 0) r.open();
        r.back(3), r.frames(60);
        CHECK(world().shownFigures() == 0);
        r.open();
        r.to({"Me"});
        CHECK(r.shows("/ 17"));
        // Cross switches, and the game does not see it.
        r.find("God mode");
        world().buttons = cross;
        for (int i = 0; i < 5; i++) r.frames(1), CHECK(world().seenByGame == 0);
        world().buttons = 0, r.frames(3);
        CHECK(r.me().isInvincible); // when it is let go, as holding it means something else
        // Left and right change a number, held they go on.
        r.to({"Movement"}), r.find("Super jump");
        CHECK(r.shows("Change"));
        r.press(right), r.press(right);
        CHECK(r.shows("4 m"));
        r.press(left);
        CHECK(r.shows("2 m"));
        r.press(right, 70);
        CHECK(!r.shows("4 m") && r.shows(" m"));
        r.press(left, 120);
        CHECK(r.shows("0 m"));
        // The Circle that closes is not seen by the game, neither while it is held.
        r.back(2);
        world().buttons = circle;
        for (int i = 0; i < 60; i++) r.frames(1), CHECK(world().seenByGame == 0);
        world().buttons = 0, r.frames(60);
        CHECK(world().shownFigures() == 0);
        world().buttons = circle | cross;
        r.frames(2);
        CHECK(world().seenByGame == (circle | cross));
        world().buttons = 0, r.frames(3);
        // A Cross that is held when the menu opens, as with the handbrake, does nothing in it.
        world().buttons = cross | r1, r.frames(2), world().buttons = cross | r1 | down, r.frames(3);
        CHECK(world().seenByGame == (cross | r1));
        world().buttons = cross, r.frames(20), world().buttons = 0, r.frames(10);
        CHECK(world().shownFigures() > 0 && r.shows("1 / 12") + r.shows("4 / 12") > 0);
        // The same buttons close it too.
        world().buttons = r1, r.frames(2), r.press(r1 | down), r.frames(60);
        CHECK(world().shownFigures() == 0);
        // Ten at once in a list.
        r.open(), r.back(0);
        r.to({"Spawn a vehicle"});
        r.to({"By class", "Boat"});
        CHECK(r.shows("1 / 32"));
        r.press(right), r.frames(20);
        CHECK(r.shows("11 / 32") && world().count(2) == 0);
        r.press(left), r.frames(20);
        CHECK(r.shows("1 / 32"));
    });
}

void usualList() {
    Run r(Run::list);
    r.play([&] {
        r.open();
        CHECK(r.shows("CHANCLA") && r.shows("TOYS") && r.shows("SETTINGS") && r.shows("SELECT") && r.shows("CLOSE"));
        r.press(down), r.press(down), r.press(down), r.press(cross), r.frames(30);
        CHECK(r.shows("GOD MODE") && r.shows("BACK") && r.shows("Nothing hurts you"));
        r.press(cross);
        CHECK(r.me().isInvincible && r.shows("ON"));
        for (int i = 0; i < 6; i++) r.press(down);
        r.frames(20);
        CHECK(r.shows("CHANGE"));
        r.press(circle), r.frames(30);
        CHECK(r.shows("4 / 12"));
        r.press(circle), r.frames(200);
        CHECK(world().shownFigures() == 0);
    });
}

// The Deck at the lower edge with Cross and Circle.
void usualDeck() {
    Run r(Run::deck);
    r.play([&] {
        r.open();
        CHECK(r.shows("TOYS") && r.shows("SETTINGS") && r.shows("RAMP CAR") && r.shows("MOVE") && r.shows("OPEN") && r.shows("CLOSE"));
        // It lies at the lower edge: nothing of it is in the upper half.
        const std::string all = world().svg();
        CHECK(!all.empty());
        r.press(right), r.press(right), r.press(right), r.press(cross), r.frames(30); // Me
        CHECK(r.shows("GOD MODE") && r.shows("BACK") && r.shows("SELECT"));
        world().buttons = cross;
        for (int i = 0; i < 5; i++) r.frames(1), CHECK(world().seenByGame == 0);
        world().buttons = 0, r.frames(3);
        CHECK(r.me().isInvincible);
        r.press(right), r.frames(20);
        CHECK(r.shows("UNLIMITED FOCUS") && r.shows("HEAL"));
        for (int i = 0; i < 5; i++) r.press(right);
        r.frames(20);
        CHECK(r.shows("WANTED LEVEL") && r.shows("CHANGE") && r.shows("7 / 17"));
        r.press(up), r.press(up), r.press(up), r.press(down), r.frames(120);
        CHECK(world().stars == 2);
        r.press(up, 90), r.frames(world().hasPoliceList() ? 4000 : 120); // held: all the way
        CHECK(world().stars == 6);
        for (int i = 0; i < 6; i++) r.press(left);
        r.frames(20);
        CHECK(r.shows("1 / 17"));
        r.press(up), r.press(down); // nothing to change there
        CHECK(r.me().isInvincible && r.shows("1 / 17"));
        r.press(circle), r.frames(30);
        r.press(right), r.press(cross), r.frames(30); // Get a vehicle
        r.press(cross), r.frames(30);
        for (int i = 0; i < 25 && !r.shows("BOAT"); i++) r.press(right), r.frames(20);
        while (!r.shows("32 / 32") && !r.shows("1 / 32")) { r.press(cross), r.frames(30); if (r.shows("/ 32")) break; r.press(circle), r.frames(30), r.press(right), r.frames(20); }
        CHECK(r.shows("1 / 32") && r.shows("JUMP 10") && r.shows("USE"));
        r.press(up), r.frames(20);
        CHECK(r.shows("11 / 32"));
        r.press(down), r.frames(20);
        CHECK(r.shows("1 / 32"));
        r.press(circle, 80), r.frames(200);
        CHECK(world().shownFigures() == 0);
    });
}

void padOnlyList() {
    Run r(Run::list, true);
    r.play([&] {
        r.open();
        r.press(down), r.press(down), r.press(down), r.press(right), r.frames(30);
        CHECK(r.shows("GOD MODE") && r.shows("BACK"));
        world().buttons = cross | circle, r.frames(3);
        CHECK(world().seenByGame == (cross | circle));
        world().buttons = 0, r.frames(3);
        r.press(right);
        CHECK(r.me().isInvincible);
        r.press(left), r.press(left), r.frames(200);
        CHECK(world().shownFigures() == 0);
    });
}

// A switch and an action on buttons that work while the menu is closed.
void quickButtons() {
    Run r;
    r.play([&] {
        const auto combo = [&](uint32_t arrow) {
            world().buttons = r1, r.frames(3);
            CHECK(world().seenByGame == r1);
            world().buttons = r1 | arrow;
            for (int i = 0; i < 6; i++) r.frames(1), CHECK(world().seenByGame == r1); // the arrow is hidden from its first moment
            world().buttons = 0, r.frames(5);
        };
        world().buttons = r1, r.frames(3), world().buttons = r1 | up, r.frames(3);
        CHECK(world().seenByGame == (r1 | up)); // nothing on it: the game's
        r.press(0), r.frames(10);
        r.open();
        r.to({"Me"});
        r.find("God mode"), r.press(cross, 60), r.frames(5);
        CHECK(!r.me().isInvincible && r.shows("R1 + D-pad Up")); // held: does not switch
        r.press(cross), r.frames(3), CHECK(r.me().isInvincible);
        r.press(cross), r.frames(3), CHECK(!r.me().isInvincible);
        r.find("Heal"), r.press(cross, 60), r.frames(5);
        CHECK(r.shows("R1 + D-pad Right"));
        r.find("Wanted level"), r.press(cross, 60); // a number cannot
        r.find("Never wanted"), r.press(cross, 60), r.press(cross, 60), r.frames(5); // on to the next, and off again
        CHECK(r.shows("only on the quick wheel")); // where it is from the beginning
        r.press(circle, 80), r.frames(60);
        combo(up), CHECK(r.me().isInvincible);
        combo(up), CHECK(!r.me().isInvincible);
        r.me().health = 20;
        combo(right), CHECK(r.me().health > 20);
        world().buttons = up, r.frames(3), CHECK(world().seenByGame == up && !r.me().isInvincible); // without R1 it is the game's
        r.press(0), r.frames(10);
        world().buttons = r1 | l2 | r2, r.frames(3), CHECK(world().seenByGame == (r1 | l2 | r2));
        r.press(0), r.frames(10);
        r.open();
        CHECK(world().shownFigures() > 0);
                r.go({"Settings", "Buttons", "Quick buttons"});
        CHECK(r.shows("God mode") && r.shows("Heal") && r.shows("free"));
        r.to({"R1 + D-pad Up"});
        CHECK(!r.shows("God mode"));
    });
    CHECK(r.kept().option[20] == 0 && r.kept().option[21] != 0);
    Run again;
    again.disk = r.disk;
    again.play([&] {
        again.me().health = 20;
        world().buttons = r1, again.frames(3), world().buttons = r1 | right, again.frames(3), again.press(0);
        CHECK(again.me().health > 20); // also the next time
    });
}

// Another menu is at work: its call and its pointers are in the game. Nothing
// is changed then.
void anotherMenuIsIn() {
    Run r;
    const uint64_t call = world().live(Fact::FrameCall), theirs = 0x10000440;
    const auto far = static_cast<int32_t>(theirs - (call + 5));
    std::memcpy(reinterpret_cast<void*>(World::real(call + 1)), &far, 4);
    world().var<uint64_t>(Fact::RenderSlot) = theirs + 0x40, world().var<uint64_t>(Fact::PadSlot) = theirs + 0x80;
    remember();
    r.console.runsFrames = false;
    r.go();
    CHECK(r.outcome == Outcome::Refused && r.console.noticeHas("Another menu is in the game") && r.console.writes == 0 && isUntouched());
    world().reset(); // so that nothing calls it
}

// Should the game leave story mode: all off in that moment, and out.
void storyModeOnly() {
    {
        Run r;
        r.console.at(Run::ready, [&] {
            const Handle car = r.drive(10);
            r.open();
            r.to({"Me", "God mode"}), r.back();
            r.to({"Toys", "Ramp car", "Ramp car"});
            for (int i = 0; i < 90; i++) world().extra(car).velocity.y = 10, r.frames(1);
            CHECK(r.me().isInvincible && world().count(4) == 1);
            world().isOnline = true;
            r.frames(20); // a third of a second
            CHECK(!r.me().isInvincible && world().count(4) == 0);
        });
        r.go();
        CHECK(r.outcome == Outcome::Left && r.isClean() && r.console.logHas("not in story mode any more"));
    }
    {
        Run r; // a version where it says yes all the time
        world().isOnlineAlways = true;
        r.play([&] { r.open(), r.to({"Me", "God mode"}), r.frames(60), CHECK(r.me().isInvincible); });
        CHECK(r.console.logHas("cannot be used"));
    }
}

// Natives that are not where the table says, but somewhere else in the code.
void movedNatives() {
    Run r;
    for (const Fact f : {Fact::SetInvincible, Fact::Surface}) {
        auto* const id = reinterpret_cast<uint64_t*>(World::real(world().idAt[static_cast<uint32_t>(f)]));
        const uint64_t value = world().version.rows[static_cast<int>(f)].extra;
        std::memset(id, 0x90, 8);
        // Behind the start of another function of the game's own table, where nothing else is.
        const uint64_t there = World::base + 0x2000 + 0x5000 * (f == Fact::Surface ? 7 : 9);
        std::memcpy(reinterpret_cast<void*>(World::real(there + 0x31)), &value, 8);
    }
    {
        // This one is in two functions: nobody can say which is the right one.
        auto* const id = reinterpret_cast<uint64_t*>(World::real(world().idAt[static_cast<uint32_t>(Fact::Wind)]));
        const uint64_t value = world().version.rows[static_cast<int>(Fact::Wind)].extra;
        std::memset(id, 0x90, 8);
        for (const int k : {11, 13}) std::memcpy(reinterpret_cast<void*>(World::real(World::base + 0x2000 + 0x5000 * static_cast<uint64_t>(k) + 0x40)), &value, 8);
    }
    r.console.at(100000, [&] { r.console.leaveAsked = true; });
    chancla::Game game;
    std::string why;
    game.pid = World::pid;
    chancla::Inspector inspector(r.console);
    CHECK(inspector.inspect(game, why) == chancla::Verdict::Good);
    CHECK(game.at(Fact::Surface) == World::base + 0x2000 + 0x5000 * 7 && game.usable(Fact::SetInvincible) == World::base + 0x2000 + 0x5000 * 9);
    CHECK(game.usable(Fact::Wind) == 0 && game.missing.count() == 1 && r.console.logHas("in several functions"));
}

void lastProblems() {
    Run r;
    r.console.at(Run::ready, [&] {
        r.open();
        r.to({"Weapons", "Categories", "Pistols"});
        r.back(3);
        world().starsForbidden = true;
        r.to({"Me"});
        r.set("Wanted level", 2);
        r.frames(400);
        CHECK(r.shows("S1: the story allows none right now"));
        r.back();
        r.to({"Settings", "Help and problems", "Last problems"});
        CHECK(r.shows("S1 Wanted level: the story allows none right now"));
        r.back();
        r.to({"Log of now"});
        CHECK(r.shows("stars: asked for 2"));
        r.back(3);
        r.to({"Me"});
        r.find("Heal"), r.press(cross);
        r.console.linkForTests(chancla::Image(guest).linkAt()).doing = chancla::Link::doingAction; // it closes right in there
        r.console.linkForTests(chancla::Image(guest).linkAt()).calling = 1 + static_cast<uint32_t>(Fact::SetHealth);
        r.console.runsFrames = false;
        r.console.die();
    });
    r.go();
    CHECK(r.outcome == Outcome::GameClosed && r.console.logHas("C1 closed in \"Heal\" in set_health"));
    Run again;
    again.disk = r.disk;
    again.play([&] {
        CHECK(again.console.logHas("Heal"));
        again.open();
        again.to({"Settings", "Help and problems", "Last problems"});
        CHECK(again.shows("C1 closed in \"Heal\" in set_health") && again.shows("S1 Wanted level"));
        again.back();
        again.to({"Log of last time"});
        CHECK(again.shows("chosen: Heal"));
    });
}

void money() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Me", "Get $10,000"});
        r.frames(120);
        CHECK(world().calls[Fact::MoneyGive] == 1 && r.shows("10146 dollars"));
        r.press(cross), r.frames(120);
        CHECK(r.shows("20000 dollars"));
        r.press(cross), r.frames(3);
        CHECK(world().calls[Fact::MoneyGive] == 2 && r.shows("the wallet is full"));
    });
}

void starsAndPolice() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Me"});
        // The number on the dial is the number in the game, up and down.
        for (const int step : {2, 1, -2, 4, -3, -2}) {
            static int want;
            want = std::max(0, std::min(6, want + step));
            r.set("Wanted level", step);
            r.frames(120);
            if (!CHECK(world().stars == want)) printf("    wanted %d, got %d\n", want, world().stars);
            r.frames(200);
            CHECK(want == 0 ? world().police == 0 : world().police > 0);
        }
        // A story that allows two for now.
        world().starsAllowed = 2;
        r.set("Wanted level", 4), r.frames(120);
        CHECK(world().stars == 4 && world().starsAllowed == 5);
        // Never wanted, with stars already there: gone at once, and none come back.
        r.to({"Never wanted"});
        r.frames(3);
        CHECK(world().stars == 0 && world().starsAllowed == 0);
        world().stars = 3, r.frames(4);
        CHECK(world().stars == 0);
        world().searchGoesOn = true, r.frames(4);
        CHECK(!world().searchGoesOn);
        // Stars from the dial win over it.
        r.set("Wanted level", 3), r.frames(120);
        CHECK(world().stars == 3 && world().starsAllowed == 5 && !world().starsOff);
        r.to({"Never wanted"}), r.frames(3), r.press(cross), r.frames(5);
        CHECK(world().starsAllowed == 5 && !world().starsOff);
        // The dial follows what the player gets by themselves.
        world().stars = 1, r.frames(60);
        CHECK(r.find("Wanted level") && r.shows("1"));
        r.to({"Lock wanted level"});
        r.set("Wanted level", 1), r.frames(120), world().stars = 0, r.frames(160);
        CHECK(world().stars == 2);
        world().stars = 0;
    });
}

void sixStars() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Me"});
        r.set("Wanted level", 5), r.frames(300);
        CHECK(world().stars == 5 && world().police > 0 && world().scoreMost == 17010);
        const int there = world().police;
        r.set("Wanted level", 1), r.frames(120);
        CHECK(world().stars == 6 && world().starsAllowed == 6 && world().police >= there);
        world().scoreMost = 17010, r.frames(90); // the game puts it back
        CHECK(world().scoreMost > 17010);
        r.set("Wanted level", -3), r.frames(120);
        CHECK(world().stars == 3 && world().starsAllowed == 5 && world().scoreMost == 17010);
        r.set("Wanted level", 9), r.frames(120);
        CHECK(world().stars == 6 && r.shows("6"));
        world().stars = 0, r.frames(90); // the end of a chase
        CHECK(world().starsAllowed == 5 && world().scoreMost == 17010);
        r.set("Wanted level", 6), r.frames(120);
        CHECK(world().stars == 6);
        r.to({"Never wanted"}), r.frames(5);
        CHECK(world().stars == 0 && world().starsAllowed == 0 && world().scoreMost == 17010);
        r.press(cross), r.frames(5);
        CHECK(world().starsAllowed == 5);
        r.set("Wanted level", 6), r.frames(120);
    });
    CHECK(world().starsAllowed == 5 && world().scoreMost == 17010); // also when the menu leaves
}

void policeAtSix() {
    Run r;
    const auto before = World::policeList();
    const bool knows = world().hasPoliceList();
    using Numbers = std::pair<int, int>;
    const auto isUsual = [] { return World::policeNumbers() == Numbers{6, 5}; };
    const auto isLifted = [&] { return World::policeNumbers() == (knows ? Numbers{0, 6} : Numbers{6, 5}); };
    const auto differences = [&] {
        const auto now = World::policeList();
        int n = 0;
        for (size_t i = 0; i < now.size(); i++) n += now[i] != before[i];
        return n;
    };
    r.play([&] {
        if (knows) CHECK(World::policeCome(1) && World::policeCome(3) && World::policeCome(5) && !World::policeCome(6));
        r.open();
        r.to({"Me"});
        r.set("Wanted level", 5), r.frames(200);
        CHECK(differences() == 0 && isUsual());
        r.set("Wanted level", 1), r.frames(120);
        CHECK(world().stars == 6 && isLifted() && differences() == (knows ? 4 : 0)); // the four that ended at 5, and nothing else
        const int there = world().police;
        r.frames(600);
        CHECK(knows ? world().police > there + 3 : world().police == there);
        if (knows) CHECK(World::policeCome(5) && World::policeCome(6));
        r.set("Wanted level", -1), r.frames(120);
        CHECK(world().stars == 5 && differences() == 0 && isUsual());
        CHECK(!knows || World::searchStars() == 5);
        r.set("Wanted level", 1), r.frames(120);
        CHECK(world().stars == 6);
        world().stars = 0, r.frames(90); // the end of a chase
        CHECK(differences() == 0 && isUsual());
        // Straight to six: the player has six, the search five, also after each crime, and new ones come.
        r.set("Wanted level", 6), r.frames(120);
        CHECK(world().stars == 6 && isLifted() && r.shows("6"));
        const int then = world().police;
        int atSix = 0;
        int shown = 6;
        for (int i = 0; i < 600; i++) r.frames(1), atSix += knows && World::searchStars() == 6, shown = knows ? std::min(shown, world().starsShown()) : 6;
        CHECK(shown == 6 && (!knows || (lawBytes() != places[4] && world().starsShown(false) == 5))); // six on the screen, and nothing else is told about others
        CHECK(knows ? world().police > then + 3 && atSix <= 7 : world().police == then);
        // Fewer again: the search has as many as the player.
        r.set("Wanted level", -2), r.frames(120);
        CHECK(world().stars == 4 && isUsual() && (!knows || (World::searchStars() == 4 && world().starsShown() == 4)));
        r.set("Wanted level", 1), r.frames(120);
        CHECK(world().stars == 5 && (!knows || world().starsShown() == 5));
        r.set("Wanted level", -1), r.frames(120);
        r.set("Wanted level", 2), r.frames(120);
        CHECK(world().stars == 6 && isLifted());
    });
    CHECK(differences() == 0 && isUsual()); // also when the menu leaves
    if (!knows) return;
    Run again;
    again.play([&] {
        again.open();
        again.to({"Me"});
        again.set("Wanted level", 6), again.frames(120);
        World::dropPoliceUnits(); // the game gives up a part: nothing is written there any more
        const auto now = World::policeList();
        again.set("Wanted level", -3), again.frames(120);
        const auto after = World::policeList();
        int n = 0;
        for (size_t i = 0; i < now.size(); i++) n += now[i] != after[i];
        CHECK(world().stars == 3 && n == 3);
    });
}

void everybodyRuns() {
    Run r;
    std::vector<Handle> people;
    r.play([&] {
        for (int i = 0; i < 12; i++) people.push_back(world().make(3, 0x4444444444444444, {90 + 2.0f * static_cast<float>(i), 215, World::ground + 1}, 0, 3));
        const Handle officer = world().make(3, 0x98de1b2a94c0e721, {101, 205, World::ground + 1}, 0, 3), ofMission = world().make(3, 0x4444444444444444, {99, 205, World::ground + 1}, 0, 7);
        const Handle far = world().make(3, 0x4444444444444444, {100, 400, World::ground + 1}, 0, 3), car = r.traffic(104, 210);
        const Handle driver = world().make(3, 0x4444444444444444, {104, 210, World::ground + 1}, 0, 3);
        world().sit(driver, car);
        r.open();
        r.to({"World and time", "Streets"});
        const auto runs = [&](Handle who) { return world().extra(who).pace == 3; };
        r.find("Everybody runs"), r.press(cross), r.frames(120);
        for (const Handle p : people) CHECK(world().extra(p).isFleeing && runs(p) && world().extra(p).isCalm);
        CHECK(world().extra(driver).isFleeing && !world().extra(officer).isFleeing && !world().extra(ofMission).isFleeing && !world().extra(far).isFleeing);
        CHECK(world().calls[Fact::Flee] == 13);
        r.frames(500);
        CHECK(world().calls[Fact::Flee] == 13 && world().calls[Fact::GoTo] == 0 && !r.shows("W1") && !r.shows("W2")); // each only once
        r.press(cross), r.frames(30);
        for (const Handle p : people) CHECK(!world().extra(p).isFleeing && !runs(p) && !world().extra(p).isCalm);
        // The order to flee does nothing: they are sent away instead.
        const auto back = [&] {
            for (int i = 0; i < 12; i++) world().setPlace(people[i], {90 + 2.0f * static_cast<float>(i), 215, World::ground + 1});
            world().extra(car).velocity = {}, world().setPlace(car, {104, 210, World::ground + 1});
        };
        back(), world().fleeingWorks = false;
        r.press(cross), r.frames(250);
        for (const Handle p : people) CHECK(runs(p) && world().place(p).y > 217);
        r.frames(300);
        CHECK(world().calls[Fact::GoTo] == 12 && !r.shows("W1"));
        r.press(cross), r.frames(30);
        // Nor does that: it says how far it got.
        back(), world().walkingWorks = false;
        r.press(cross), r.frames(500);
        CHECK(r.shows("W1: 13 told, 0 flee, 0 run"));
        r.press(cross), r.frames(200);
        // Nobody who may be told.
        for (const Handle p : people) world().setPlace(p, {500, 900, World::ground + 1});
        world().setPlace(car, {520, 900, World::ground + 1}), world().sit(driver, {}), world().setPlace(driver, {520, 900, World::ground + 1});
        for (int i = 0; i < 3; i++) world().make(3, 0x4444444444444444, {101 + static_cast<float>(i), 212, World::ground + 1}, 0, 7);
        r.press(cross), r.frames(500);
        CHECK(r.shows("W2: 6 near, 0 to tell"));
    });
    CHECK(r.console.logHas("everybody runs: flee 13") && r.console.logHas("everybody runs: run 13") && r.console.logHas("everybody runs: sent away 12"));
}

void moves() {
    for (const bool tells : {true, false}) { // also when the game does not tell that somebody jumps
        Run r;
        r.play([&] {
            world().tellsJumps = tells;
            const auto height = [&] { return world().place(world().player).z - World::ground - 1; };
            const auto jump = [&](uint32_t button, int n) {
                float highest = 0;
                r.press(button);
                for (int i = 0; i < n; i++) r.frames(1), highest = std::max(highest, height());
                return highest;
            };
            CHECK(jump(cross, 100) < 1.6f); // without us
            r.open();
            r.to({"Me", "Movement"});
            r.set("Super jump", 5);
            r.back(3), r.frames(60);
            float high = jump(cross, 260);
            if (!CHECK(high > 8.5f && high < 14)) printf("    %g m\n", high);
            CHECK(height() < 0.1f);
            r.open(), r.to({"Me", "Movement"}), r.set("Super jump", -5), r.set("Extra jumps", 2), r.back(3), r.frames(60);
            r.press(cross), r.frames(22);
            high = jump(cross, 34);
            high = std::max(high, jump(cross, 160));
            if (!CHECK(high > 4)) printf("    %g m\n", high);
            CHECK(jump(cross, 3) >= 0), r.frames(100);
            // Square jumps with the game's Classic buttons.
            world().jumpButton = square;
            r.press(square), r.frames(22);
            high = jump(square, 200);
            if (!CHECK(high > 2.6f)) printf("    tells %d, %g m\n", tells, high);
            world().jumpButton = cross;
            r.open(), r.to({"Me", "Movement"}), r.set("Super jump", 6), r.to({"Ground slam"}), r.back(3), r.frames(60);
            const Handle near = r.traffic(world().place(world().player).x + 6, world().place(world().player).y);
            r.press(cross), r.frames(60);
            CHECK(height() > 5);
            r.press(circle), r.frames(40);
            CHECK(height() < 0.6f && (world().extra(near).velocity.x > 0.5f || world().place(near).x > 107));
        });
        CHECK(!r.console.logHas("problem J2"));
    }
}

void otherWaysToOpen() {
    for (const int how : {1, 2}) {
        Run r;
        chancla::Saved s = r.kept();
        s.option[18] = how, s.seal();
        std::memcpy(r.disk.data(), &s, sizeof s);
        const uint32_t shoulder = 0x400u;
        r.play([&] {
            r.press(down), r.press(down), r.frames(20);
            CHECK((world().shownFigures() > 0) == (how == 1));
            if (how == 1) return;
            world().buttons = shoulder;
            r.frames(2);
            CHECK(world().seenByGame == shoulder);
            r.press(shoulder | down);
            r.frames(20);
            CHECK(world().shownFigures() > 0);
            r.press(shoulder), r.press(shoulder | down);
            r.frames(40);
            CHECK(world().shownFigures() == 0);
        });
    }
}

void pauseHidesAndGivesBack() {
    Run r;
    r.play([&] {
        r.open();
        CHECK(world().shownFigures() > 0);
        world().isPaused = true;
        r.frames(30);
        CHECK(world().shownFigures() == 0);
        world().buttons = up;
        r.frames(2);
        CHECK(world().seenByGame == up);
        r.press(0);
        world().isPaused = false;
        r.frames(5);
        CHECK(world().shownFigures() > 0);
    });
}

void anotherSaveIsLoaded() {
    Run r;
    r.console.at(Run::ready, [&] {
        r.open();
        auto next = std::make_unique<Movie>(world().hud->path.c_str(), 25);
        std::memcpy(world().hud->holder + 0xc0, next->holder + 0xc0, 8);
        static std::vector<std::unique_ptr<Movie>> old;
        const uint64_t holder = world().hud->at();
        old.push_back(std::move(world().hud));
        world().hud = std::move(next);
        using F = uint64_t (*)(uint64_t);
        for (int i = 0; i < 300; i++) {
            r.console.now += 16;
            world().frameCount++;
            world().scripts();
            reinterpret_cast<F>(world().routineAt(Fact::RenderSlot))(holder);
        }
        CHECK(world().shownFigures() > 0);
        r.console.die();
    });
    r.go();
    CHECK(r.outcome == Outcome::GameClosed && r.rulesKept() && r.console.logHas("hud: gone"));
}

void engineRefusesObjects() {
    Run r;
    world().refuseObjects = 5;
    r.console.at(20000, [&] {
        CHECK(r.console.noticeHas("Ready"));
        r.open();
        CHECK(world().shownFigures() > 0);
        r.console.leaveAsked = true;
    });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean() && r.console.logHas("refused object"));
}

void settingsStay() {
    Run r;
    r.disk.clear(); // the very first time
    r.play([&] {
        r.open(); // the panel is what comes first
        CHECK(r.shows("Toys"));
        r.press(up), r.press(up), r.press(cross), r.frames(20); // Settings is the last one, above the search bar
        CHECK(r.shows("Settings") && r.shows("Panel"));
        r.press(left), r.frames(20);
        CHECK(r.shows("SETTINGS") && r.shows("List"));
        r.press(right), r.frames(20);
        r.set("Colour", 2);
        r.find("Save my settings"), r.press(cross);
        r.back(2);
        r.open();
        r.to({"Me", "God mode"});
        r.press(circle, 60); // hold: close
        r.frames(80);
    });
    CHECK(!r.me().isInvincible && r.me().proofs == 0x12); // out means out
    const chancla::Saved s = r.kept();
    CHECK(s.isGood(sizeof s) && s.option[0] == 2 && s.option[1] == 2 && s.option[6] == 1);
    Run again;
    again.disk = r.disk;
    again.play([&] { CHECK(again.me().isInvincible); });
}

// Browsers: groups, long lists, favourites, search, what was used last.
void browsing() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Spawn a vehicle", "By class", "Super"});
        CHECK(r.shows("1 / 8"));
        const std::string name = world().chosenRow();
        r.frames(20);
        CHECK(world().spritesShown > 0 && world().pictures <= 7);
        r.press(cross, 45); // long: a favourite
        CHECK(r.shows("favourite") && world().count(2) == 0);
        r.back(2);
        CHECK(r.find("Favourites") && r.shows("1"));
        r.press(cross), r.frames(20);
        CHECK(world().chosenRow() == name && r.shows("1 / 1"));
        r.press(cross); // short: bring it
        r.frames(60);
        CHECK(world().count(2) == 1 && r.me().car.low);
        const uint64_t model = world().modelOf(r.me().car);
        CHECK(model != 0 && world().extra(r.me().car).isKept && world().extra(r.me().car).engine == 1);
        CHECK(world().askedModels[model] == 0);
        r.back();
        // Search, with the console's keyboard. Nothing pressed there reaches the menu.
        r.find("Search");
        world().typed = "VAPID domin";
        world().buttons = cross;
        r.frames(2);
        world().buttons = cross | square;
        r.frames(3);
        world().buttons = 0;
        r.frames(30);
        CHECK(r.shows("VAPID domin") && world().chosenRow().find("Dominator") != std::string::npos);
        r.press(cross);
        r.frames(70);
        CHECK(world().count(2) == 1); // the one before is gone
        r.back();
        r.find("Last used");
        CHECK(r.shows("2"));
        r.back(1);
        // The longest list, from one end to the other with a held button.
        r.to({"People"});
        r.find("Categories"), r.press(cross), r.frames(20);
        r.find("Missions"), r.press(cross), r.frames(20);
        CHECK(r.shows("1 / 486"));
        world().buttons = down;
        r.frames(700);
        world().buttons = 0;
        r.frames(40);
        CHECK(r.shows("486 / 486"));
        r.press(down), r.frames(30);
        CHECK(r.shows("1 / 486"));
        // And with a finger.
        world().finger = {.count = 1, .x = 900, .y = 100};
        r.frames(3);
        for (int i = 0; i < 20; i++) world().finger.y += 20, r.frames(1);
        world().finger.count = 0;
        r.frames(30);
        CHECK(!r.shows("1 / 486"));
    });
    const chancla::Saved s = r.kept();
    CHECK(s.favourite[0][0] != 0 && s.recent[0][0] != 0 && s.recent[0][1] != 0);
}

// ---------------------------------------------------------------- what it does

void body() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Me", "God mode"});
        CHECK(r.me().isInvincible && r.me().proofs == 0xff && r.me().scale[7] == 0 && r.me().scale.size() == 9);
        r.me().isInvincible = false; // the game forgets it
        r.frames(20);
        CHECK(r.me().isInvincible);
        world().mayAttackMe = true;
        const Handle jason = world().player;
        world().player = world().lucia; // the story goes on with somebody else
        r.frames(3);
        CHECK(!world().extra(jason).isInvincible && world().extra(jason).proofs == 0x12 && r.me().isInvincible);
        world().player = jason;
        r.frames(3);
        world().stars = 3;
        r.press(cross); // god mode off
        CHECK(!r.me().isInvincible && r.me().proofs == 0x12 && world().stars == 3);
        r.to({"Never wanted"});
        CHECK(world().stars == 0);
        r.press(cross);
        r.to({"Heal"});
        CHECK(r.me().health == 200);
        r.to({"Movement"}), r.set("Run speed", 8), r.back();
        const float from = world().place(world().player).y;
        for (int i = 0; i < 30; i++) r.me().velocity = {0, 5, 0}, r.frames(1);
        CHECK(world().place(world().player).y - from > 5);
        r.set("Invisible", 1);
        r.frames(30);
        CHECK(r.me().alpha == 60);
    });
    CHECK(r.me().alpha == 255);
}

void starsThatNeedMore() {
    for (int need = 0; need <= 3; need++) {
        Run r;
        r.play([&] {
            world().starsNeed = need;
            r.open();
            r.to({"Me", "Never wanted"});
            world().stars = 3;
            r.frames(80);
            CHECK(world().stars == 0);
            r.frames(20);
        });
    }
}

void vehicles() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(20);
        r.open();
        r.to({"My vehicle", "Vehicle god mode"});
        r.frames(20);
        CHECK(world().extra(car).isInvincible);
        r.to({"Repair"});
        CHECK(world().calls[Fact::CarFix] == 1);
        r.to({"Car workshop", "Max upgrades"});
        CHECK(world().extra(car).parts.contains(0x587b20f4));
        r.to({"Paint and lights"});
        r.set("Main colour", 1);
        CHECK(world().extra(car).parts.contains(0x28fca27b));
        r.set("Neon", 2);
        CHECK(world().extra(car).parts.contains(0x3526364f));
        r.back();
        r.to({"Stance"});
        r.set("Height", -5);
        r.back(2);
        r.to({"Handling"}), r.set("Vehicle jump (L3)", 4);
        world().extra(car).velocity = {0, 20, 0};
        r.press(l3);
        CHECK(world().extra(car).velocity.z > 5);
        r.set("Vehicle jump (L3)", -4);
        r.set("Boost on L3", 5);
        r.frames(100);
        world().extra(car).velocity = {0, 10, 0};
        world().buttons = l3;
        r.frames(60);
        CHECK(world().seenByGame == l3 && world().extra(car).velocity.y > 35);
        r.press(0);
        r.back(), r.to({"Drives on water"});
        world().setPlace(car, {5000, 0, World::sea + 0.3f}), world().setAngles(car, {});
        world().extra(car).velocity = {0, 15, 0};
        const auto flat = [&] { const V v = world().extra(car).velocity; return std::sqrt(v.x * v.x + v.y * v.y); };
        const auto isLevel = [&] { const float z = world().place(car).z - World::sea; return z > 0.5f && z < 1.2f; };
        r.frames(60);
        CHECK(isLevel() && flat() > 8 && flat() < 15.5f); // no gas: it rolls on
        world().stick[5] = 255, world().buttons = r2; // gas
        r.frames(200);
        CHECK(isLevel() && flat() > 28);
        const float before = world().extra(car).angles.z;
        world().stick[0] = 255; // to the right
        r.frames(60);
        CHECK(isLevel() && world().extra(car).angles.z < before - 0.4f && flat() > 28);
        world().stick[0] = 128, world().stick[5] = 0, world().stick[4] = 255, world().buttons = l2; // brakes, then backwards
        r.frames(100);
        const V nose = {-std::sin(world().extra(car).angles.z), std::cos(world().extra(car).angles.z), 0};
        const V v = world().extra(car).velocity;
        CHECK(isLevel() && v.x * nose.x + v.y * nose.y < 12);
        r.frames(150);
        CHECK(isLevel() && flat() < 14.5f);
        world().stick[4] = 0, world().buttons = 0;
        world().setPlace(car, {100, 200, World::ground + 0.6f}), r.frames(5); // land again: hands off
        CHECK(world().extra(car).spin.z == 0);
        r.back();
        // The garage: keep it, lose it, bring it back.
        r.to({"Spawn a vehicle", "My garage"});
        r.find("Car 1"), r.press(cross);
        CHECK(r.shows("saved"));
        r.press(cross);
        r.frames(80);
        CHECK(world().count(2) == 1 && world().modelOf(r.me().car) == 0x1111111111111111);
        r.back();
        r.to({"Spawned vehicles", "Delete this one"});
        world().sit(world().player, {});
        r.frames(5);
        CHECK(world().count(2) == 0);
    });
    CHECK(r.kept().car[0].model == 0x1111111111111111);
}

void weapons() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Weapons", "Categories", "Pistols"});
        r.press(cross);
        r.frames(60);
        CHECK(std::ranges::count_if(r.me().flags, [](const auto& f) { return f.first >= 0x40000000 || f.first < -2; }) >= 1);
        CHECK(world().calls[Fact::WeaponEquipB] == 1);
        r.back(2);
        r.to({"Unlimited ammo"});
        r.frames(30);
        CHECK(world().last[Fact::AmmoEndless][2] == 1);
        r.to({"Special ammo"}), r.set("Ammo type", 1);
        world().var<V>(Fact::CameraAhead) = {0, 0.995f, -0.0999f, 0}; // at the ground ahead
        r.me().flags[-2] = true;
        r.frames(20);
        r.me().flags[-2] = false;
        CHECK(world().calls[Fact::Explode] > 0);
        r.back(), r.to({"Give all weapons"});
        r.frames(2500);
        CHECK(world().calls[Fact::WeaponHas] > 80);
    });
    CHECK(world().last[Fact::AmmoEndless][2] == 0);
}

void specialShots() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1}), lookTo(0, 14, -2);
        const auto shoot = [&] { r.me().flags[-2] = true, r.frames(2), r.me().flags[-2] = false, r.frames(10); };
        const uint32_t pistol = 0x362c337e;
        r.me().inHand = pistol, r.me().flags[static_cast<int>(pistol | 0x40000000)] = true;
        const auto somebody = [](float x, float y) { return world().make(3, 0x3333333333333333, {x, y, World::ground + 1}, 0, 3); };
        r.frames(10), r.open();
        r.to({"Weapons", "Loadouts", "Loadout 1"}), r.frames(10), r.back(), r.to({"Aim"});

        // A shot beside somebody finds them, one far off does not.
        Handle poor = somebody(101.2f, 210), other = somebody(125, 205);
        r.set("Aimbot", 1), shoot();
        CHECK(world().extra(poor).health < 80 && world().extra(other).health == 80);
        r.set("Aimbot", -1), shoot();
        CHECK(world().calls[Fact::Bullet] == 1);

        // The trigger is pulled only while somebody is right in the middle.
        r.set("Triggerbot", 2);
        int pulls = 0;
        const auto watch = [&] {
            pulls = 0;
            bool was = false;
            for (int i = 0; i < 60; i++) {
                world().buttons = l2, r.frames(1);
                const bool is = world().seenByGame & r2;
                pulls += is && !was, was = is;
            }
            world().buttons = 0, r.frames(5);
        };
        watch();
        CHECK(pulls == 0);
        world().setPlace(poor, {100, 210, World::ground + 1}), watch();
        CHECK(pulls >= 4 && !(world().seenByGame & r2));
        r.set("Triggerbot", -2), r.back(), r.to({"Special ammo"});

        const Handle car = r.traffic(100, 214);
        world().setPlace(poor, {100, 209, World::ground + 1});
        r.set("Each shot also", 3), lookTo(0, 13, -2), shoot();
        CHECK(world().extra(poor).isDead && !world().extra(car).isDead);
        r.set("Each shot also", 1), shoot();
        CHECK(!world().memory(poor)), shoot();
        CHECK(!world().memory(car));
        r.set("Each shot also", -3), lookTo(0, 1, -0.1f), shoot();
        CHECK(world().place(world().player).y > 215);
        r.set("Each shot also", 1), lookTo(0, 1, 0.2f), shoot(), r.frames(60);
        CHECK(world().count(2) == 1 && world().place(world().all(2)[0]).y > 240);
        r.set("Each shot also", -2), r.frames(40);
        CHECK(world().count(2) == 0);

        // The loadout comes back.
        r.me().flags.clear(), r.me().inHand = 0;
        r.back(), r.to({"Loadouts", "Loadout 1"}), r.frames(200);
        CHECK(r.me().inHand == pistol);
    });
}

void peopleAndThings() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"People"}), r.set("Spawn as", -1), r.to({"Categories", "Beach"});
        r.press(cross);
        r.frames(40);
        CHECK(world().calls[Fact::Wear] == 1 && world().count(3) == 2);
        r.back(2);
        r.set("Spawn as", 1);
        r.to({"Categories", "City"});
        r.press(cross), r.frames(40), r.press(down), r.press(cross), r.frames(40);
        CHECK(world().count(3) == 4);
        r.back(2);
        world().setPlace(world().player, {140, 260, World::ground + 1});
        r.frames(200);
        r.to({"Your people"});
        r.set("They do", 1);
        r.frames(20);
        CHECK(world().calls[Fact::ClipPlay] == 2);
        r.back();
        r.go({"People", "Your people", "Remove everybody"}), r.press(cross), r.back();
        r.frames(5);
        CHECK(world().count(3) == 2);
        r.set("Spawn as", -1);
        r.to({"Categories", "Animals"}); // becoming one
        const Handle me = world().player;
        r.press(cross), r.frames(60);
        CHECK(!(world().player == me) && world().extra(me).isFrozen);
        r.back(2);
        r.frames(150);
        r.to({"Back to myself"});
        r.frames(60);
        CHECK(world().player == me && !world().extra(me).isFrozen && world().count(3) == 2);
        r.go({"Me", "Clothes"}), r.set("Whole outfits", 1);
        r.frames(60);
        r.set("Whole outfits", 2);
        r.frames(80);
        CHECK(world().calls[Fact::Wear] >= 2);
        r.back();
        r.go({"World and time", "Build", "Categories", "Ramps"});
        r.press(cross), r.frames(40), r.press(down), r.press(cross), r.frames(40);
        CHECK(world().count(4) == 2);
        r.back(2);
        r.to({"Delete all"}), r.press(cross), r.frames(3);
        CHECK(world().count(4) == 0);
    });
    for (const auto& [model, count] : world().askedModels) CHECK(count == 0);
    for (const auto& [outfit, count] : world().askedOutfits) CHECK(count == 0);
}

std::vector<Handle> newPeople(const std::vector<Handle>& before) {
    std::vector<Handle> made;
    for (const Handle h : world().all(3))
        if (std::ranges::find(before, h) == before.end()) made.push_back(h);
    return made;
}

void bodyguards() {
    for (const bool followingWorks : {true, false}) {
        Run r;
        r.play([&] {
            world().followingWorks = followingWorks;
            const auto before = world().all(3);
            r.open();
            r.to({"People", "Bodyguards"});
            r.to({"Call them"});
            r.frames(500);
            const auto guards = newPeople(before);
            if (!CHECK(guards.size() == 3)) return;
            for (const Handle g : guards) {
                CHECK(world().extra(g).inHand == 0x362c337e && world().extra(g).side == 0x6f0783f5 && world().extra(g).crew.high == 5 && world().extra(g).isCalm);
            }
            // They come along.
            world().setPlace(world().player, {130, 230, World::ground + 1});
            r.frames(900);
            for (const Handle g : guards) {
                const V a = world().place(g), b = world().place(world().player);
                if (!CHECK(std::hypot(a.x - b.x, a.y - b.y) < 6)) printf("      %.1f m away, following works: %d\n", std::hypot(a.x - b.x, a.y - b.y), followingWorks);
            }
            // Somebody attacks the player: all three go for them, and stop when it is over.
            const Handle bad = world().make(3, 0x4444444444444444, {140, 235, World::ground + 1}, 0, 3), good = world().make(3, 0x4444444444444444, {136, 231, World::ground + 1}, 0, 3);
            r.frames(60);
            for (const Handle g : guards) CHECK(!world().extra(g).fights.low);
            world().extra(bad).fights = world().player;
            r.frames(60);
            for (const Handle g : guards) CHECK(world().extra(g).fights == bad);
            world().extra(bad).isDead = true;
            r.frames(60);
            for (const Handle g : guards) CHECK(!world().extra(g).fights.low);
            // Whoever is aimed at.
            world().setPlace(world().player, {136, 220, World::ground + 1});
            world().var<V>(Fact::CameraAhead) = {0, 0.99f, -0.12f, 0};
            world().buttons = l2;
            r.frames(60);
            world().buttons = 0;
            for (const Handle g : guards) CHECK(world().extra(g).fights == good);
            // Somebody else is aimed at now: they leave the first one.
            const Handle next = world().make(3, 0x4444444444444444, {128, 231, World::ground + 1}, 0, 3);
            lookTo(-8, 15, -2.2f), world().buttons = l2, r.frames(60), world().buttons = 0;
            for (const Handle g : guards) CHECK(world().extra(g).fights == next);
            // They do not shoot: they get help, and it is over soon.
            world().extra(next).health = 100, r.frames(400);
            CHECK(world().extra(next).health < 60);
            world().destroy(next), r.frames(30);
            lookTo(0, 0.99f, -0.12f), world().buttons = l2, r.frames(60), world().buttons = 0;
            CHECK(world().extra(good).side != 0 && world().extra(good).side != 0x6f0783f5); // our side hates them now
            world().destroy(good);
            r.frames(60);
            // A vehicle: they walk to it, and who takes too long is put into it.
            const Handle car = r.drive(0, {136, 220, World::ground + 0.6f});
            r.frames(200);
            for (const Handle g : guards) CHECK(world().extra(g).entering == car);
            r.frames(700);
            for (const Handle g : guards) CHECK(world().extra(g).car == car);
            world().sit(world().player, {});
            r.frames(300);
            for (const Handle g : guards) CHECK(!world().extra(g).car.low);
            // One dies, and gets up again.
            world().extra(guards[1]).isDead = true;
            r.frames(20);
            r.back();
            r.to({"Your people", "Heal, get up again"});
            CHECK(!world().extra(guards[1]).isDead);
            r.set("God mode", 1);
            for (const Handle g : guards) CHECK(world().extra(g).isInvincible);
            // Only one of them.
            r.set("Who", 2);
            r.set("Job", 1);
            r.frames(30);
            int calm = 0;
            for (const Handle g : guards) calm += world().extra(g).crew.high == 5;
            CHECK(calm == 2);
            r.to({"Remove"});
            CHECK(newPeople(before).size() == 3); // two of them, and the one who was killed
            r.set("Who", -1);
            r.to({"Let them go"});
            CHECK(newPeople(before).size() == 3);
        });
        const auto left = world().all(3);
        CHECK(left.size() >= 3);
        for (const Handle h : left) CHECK(!world().extra(h).crew.high);
    }
}

void copies() {
    Run r;
    r.play([&] {
        const auto before = world().all(3);
        r.me().inHand = 0x298d4e30;
        r.open();
        r.to({"People", "Bodyguards", "Copy myself"}), r.back();
        r.frames(80);
        auto made = newPeople(before);
        if (!CHECK(made.size() == 1)) return;
        CHECK(world().modelOf(made[0]) == world().modelOf(world().player) && world().extra(made[0]).inHand == 0x298d4e30);
        const V a = world().place(made[0]), b = world().place(world().player);
        CHECK(std::hypot(a.x - b.x, a.y - b.y) > 1);
        r.to({"Your people", "Copy them"});
        r.frames(60);
        CHECK(newPeople(before).size() == 2);
        // One from the street, who stays in the world at the end.
        const Handle street = world().make(3, 0x4444444444444444, {100, 215, World::ground + 1}, 0, 3);
        world().setPlace(world().player, {100, 205, World::ground + 1});
        for (const Handle h : newPeople(before)) if (!(h == street)) world().setPlace(h, {90, 200, World::ground + 1});
        world().var<V>(Fact::CameraAhead) = {0, 0.995f, -0.0999f, 0};
        r.to({"Who I look at"});
        CHECK(r.shows("3 of 3"));
        r.to({"The weapon I hold"});
        r.frames(60);
        CHECK(world().extra(street).inHand == 0x298d4e30);
        r.set("Clothes", 1);
        r.frames(120);
        CHECK(world().calls[Fact::Wear] == 1 && world().last[Fact::Wear][0] == street.low);
        r.back();
        r.to({"Bodyguards"});
        r.set("Who", -1), r.set("How many", -1);
        r.to({"Call them"});
        r.frames(200);
        CHECK(newPeople(before).size() == 5);
        r.back();
        r.go({"People", "Your people", "Remove everybody"}), r.press(cross);
        r.frames(10);
        CHECK(newPeople(before).size() == 1 && world().memory(street));
    });
    for (const auto& [outfit, count] : world().askedOutfits) CHECK(count == 0);
}

void clothesShop() {
    std::vector<uint8_t> disk;
    const uint64_t base = 0x44e21c90ull << 32;
    const auto slot = [](uint64_t p) { return world().slotOfPiece(static_cast<uint32_t>(p)); };
    const uint32_t head = 0xb0d1, shape = 0xb0d2;
    uint32_t aHat = 0, aShirt = 0, aDress = 0, trousers = 0;
    {
        std::ifstream f("data/pieces.tsv");
        for (std::string line; std::getline(f, line);) {
            const auto key = [&] { return static_cast<uint32_t>(std::stoul(line.substr(0, line.find('\t')), nullptr, 16)); };
            const auto has = [&](const char* t) { return line.find(t) != std::string::npos; };
            if (!aHat && has("\tHats and caps\tmen") && !has("Bucket Hat")) aHat = key();
            if (!aShirt && has("\tT-shirts and tops\tmen")) aShirt = key();
            if (!trousers && has("\tTrousers\tmen")) trousers = key();
            if (!aDress && has("\tDresses and jumpsuits\twomen")) aDress = key();
        }
    }
    Run r;
    r.play([&] {
        const Handle me = world().make(3, 0xfbf1dae41545b75d, {100, 200, World::ground + 1}, 0, 7); // Jason
        world().player = me;
        const std::vector<uint64_t> own = {head | base, shape | base, aShirt | base, trousers | base, aHat | base};
        auto& wears = world().extra(me).wears;
        wears = own;
        const auto count = [&](uint32_t s) { return std::ranges::count_if(wears, [&](uint64_t p) { return slot(p) == s; }); };
        const auto bodyIsThere = [&] { return std::ranges::count(wears, head | base) == 1 && std::ranges::count(wears, shape | base) == 1; };
        r.frames(20), r.open(), r.to({"Me", "Clothes", "What I wear"}), r.frames(60);
        CHECK(r.shows("Hat"));
        r.to({"Hat"}), r.frames(60); // off
        CHECK(count(slot(aHat)) == 0 && wears.size() == 4 && bodyIsThere());
        r.back(), r.to({"Single clothes"});
        // The next one of the kind, only the one where one stops, and it takes the place of the old one.
        for (int i = 0; i < 40 && !r.shows("T-shirts and tops"); i++) r.set("Kind", 1);
        r.set("Piece", 3), r.frames(80);
        CHECK(count(slot(aShirt)) == 1 && std::ranges::count(wears, aShirt | base) == 0 && wears.size() == 4 && bodyIsThere());
        CHECK(world().calls[Fact::DraftNew] == 2 && world().calls[Fact::CamMake] == 1);
        const uint64_t before = wears.back();
        r.set("Piece", 1), r.frames(80), r.set("Piece", -1), r.frames(80);
        CHECK(wears.back() == before);
        // Tattoos add up.
        for (int i = 0; i < 40 && !r.shows("Tattoos"); i++) r.set("Kind", 1);
        CHECK(r.shows("Tattoos"));
        for (int i = 0; i < 4; i++) r.set("Piece", 1), r.frames(80);
        CHECK(wears.size() > 5 && bodyIsThere());
        const auto tattoos = wears;
        r.to({"Categories", "Tattoos"}), r.press(cross), r.frames(80), r.press(cross), r.frames(80), r.back(2); // on, and only this one off
        CHECK(wears.size() + 1 >= tattoos.size() && wears.size() > 4);
        r.to({"Take it off"}), r.frames(80);
        CHECK(wears.size() == 4);
        // Kept, changed, and back.
        r.back(), r.to({"My looks", "My look 1"}), r.frames(20), r.back(), r.to({"Single clothes"});
        const auto kept = wears;
        r.set("Kind", -1), r.set("Piece", 1), r.frames(80);
        CHECK(wears != kept);
        r.back(), r.to({"My looks", "My look 1"}), r.frames(80), r.back(), r.to({"Single clothes"});
        CHECK(wears == kept);
        // The story changes the clothes: what was chosen comes back, when that is wanted.
        for (int i = 0; i < 40 && !r.shows("Hats and caps"); i++) r.set("Kind", 1);
        r.set("Piece", 2), r.frames(80);
        CHECK(count(slot(aHat)) == 1);
        const uint64_t hat = wears.back();
        r.back(), r.to({"Keep my clothes on"}), wears = own, r.frames(400);
        CHECK(std::ranges::count(wears, hat) == 1 && count(slot(aHat)) == 1 && bodyIsThere());
        r.to({"Keep my clothes on"}), r.to({"Single clothes"});
        // In the list: on, and off again. Only what fits Jason and is known.
        r.to({"Categories", "Hats and caps"}), r.frames(20);
        for (const auto& t : world().shownTexts()) CHECK(t != "Bucket Hat");
        r.press(cross), r.frames(80);
        const auto listed = wears;
        r.press(cross), r.frames(80);
        CHECK(count(slot(aHat)) == 0 && listed != wears);
        r.back(3);
        r.to({"Undo all changes"}), r.frames(80);
        CHECK(wears == own);
    });
    for (const auto& d : world().drafts) CHECK(!d.isTaken);
    for (const auto& [outfit, n] : world().askedOutfits) CHECK(n == 0);
    CHECK(r.console.logHas("clothes: pieces that this game does not know") && r.kept().dress[0].model == 0xfbf1dae41545b75d);
}

// A vest comes first when there is none, and only then. Everything else stays on.
void armourWithVest() {
    constexpr uint64_t base = 0x44e21c90ull << 32, vest = 0x63eebfa8 | base;
    Run r;
    r.play([&] {
        world().player = world().make(3, 0xfbf1dae41545b75d, {100, 200, World::ground + 1}, 0, 7); // Jason
        const std::vector<uint64_t> own = {0xb0d1 | base, 0xb0d2 | base};
        auto& wears = world().extra(world().player).wears;
        wears = own;
        r.frames(20), r.open(), r.to({"Me", "Armour"});
        for (int i = 0; i < 200 && !r.shows("vest on, and full"); i++) r.frames(1);
        CHECK(wears.size() == own.size() + 1 && std::ranges::count(wears, vest) == 1 && world().calls[Fact::PlateSet] == 6 && r.shows("vest on, and full"));
        r.to({"Armour"}), r.frames(100);
        CHECK(wears.size() == own.size() + 1 && world().calls[Fact::PlateSet] == 12);
        // A vest that brings nothing: it says so, and does not go on trying.
        world().vestHasPlates = false, r.to({"Armour"}), r.frames(60);
        CHECK(r.shows("this vest has no plates"));
        wears = own, r.to({"Armour"});
        for (int i = 0; i < 700 && !r.shows("did not bring any plates"); i++) r.frames(1);
        CHECK(world().calls[Fact::PlateSet] == 12 && r.shows("did not bring any plates"));
        // In a vehicle nobody can change.
        wears = own, r.drive(), r.to({"Armour"}), r.frames(100);
        CHECK(wears == own && r.shows("get out of the vehicle first"));
    });
    CHECK(r.console.logHas("armour: vest put on and filled") && r.console.logHas("armour: no plates after the vest was put on"));
    for (const auto& d : world().drafts) CHECK(!d.isTaken);
}

void movingThings() {
    std::vector<uint8_t> disk;
    {
        Run r;
        r.play([&] {
            r.open();
            r.to({"World and time", "Build", "Categories", "Ramps"});
            r.press(cross), r.frames(40);
            if (!CHECK(world().count(4) == 1)) return;
            const Handle a = world().all(4)[0];
            r.back(2);
            r.to({"Move and copy"});
            const V from = world().place(a);
            r.set("Step", 1); // 2 m
            r.set("Left, right", 2);
            r.set("Near, far", 1);
            r.set("Down, up", 1);
            V p = world().place(a);
            CHECK(std::abs(p.x - from.x - 4) < 0.01f && std::abs(p.y - from.y - 2) < 0.01f && std::abs(p.z - from.z - 2) < 0.01f && world().extra(a).isFrozen);
            r.set("Turn", 2);
            CHECK(std::abs(world().extra(a).angles.z + 30 * 3.14159f / 180) < 0.01f);
            r.set("Tilt", 1);
            CHECK(std::abs(world().extra(a).angles.x - 15 * 3.14159f / 180) < 0.01f);
            r.to({"Straight", "On the ground"});
            CHECK(std::abs(world().place(a).z - World::ground) < 0.05f && world().extra(a).angles.x == 0);
            r.to({"Copy it"});
            r.frames(40);
            if (!CHECK(world().count(4) == 2)) return;
            r.find("Which");
            CHECK(r.shows("2 of 2"));
            const Handle b = world().all(4)[1];
            const V one = world().place(a), two = world().place(b);
            CHECK(std::abs(std::hypot(one.x - two.x, one.y - two.y) - 3) < 0.05f && std::abs(world().extra(b).angles.z - world().extra(a).angles.z) < 0.01f);
            r.set("Solid", 1);
            CHECK(!world().extra(b).hasCollision);
            r.set("Freeze", 1);
            CHECK(!world().extra(b).isFrozen);
            // Something of the world, with a model that is in no list.
            const Handle bench = world().make(4, 0x7777777777777777, {100, 212, World::ground + 0.5f}, 0.5f, 3);
            world().setPlace(a, {60, 260, World::ground}), world().setPlace(b, {63, 260, World::ground});
            world().var<V>(Fact::CameraAhead) = {0, 0.99f, -0.14f, 0};
            r.to({"Copy what I look at"});
            r.frames(40);
            int benches = 0;
            for (const Handle h : world().all(4)) benches += world().modelOf(h) == 0x7777777777777777;
            CHECK(benches == 2 && world().memory(bench));
            // Carried, it goes where the player looks.
            r.to({"Carry it"});
            r.frames(20);
            world().var<V>(Fact::CameraAhead) = {0.7f, 0.7f, -0.14f, 0};
            r.frames(20);
            Handle carried = {};
            for (const Handle h : world().all(4)) if (world().modelOf(h) == 0x7777777777777777 && !(h == bench)) carried = h;
            CHECK(carried.low && world().place(carried).x > 104);
            r.to({"Carry it"});
            r.back();
            r.to({"Saved builds", "Build 1"});
            CHECK(r.shows("3 things"));
            r.frames(60);
            r.back();
            r.to({"Delete all"}), r.press(cross), r.frames(3);
            CHECK(world().count(4) == 1);
            r.to({"Saved builds", "Build 1"});
            r.frames(200);
            CHECK(world().count(4) == 4);
            r.back();
            r.to({"Delete all"}), r.press(cross), r.frames(3);
            r.to({"Saved builds"});
            world().setPlace(world().player, {900, 900, World::ground + 1});
            r.to({"Build 1"});
            CHECK(r.shows("m away"));
            r.set("Bring it", 1);
            r.to({"Build 1"});
            r.frames(200);
            CHECK(world().count(4) == 4);
        });
        disk = r.disk;
    }
    // The next evening it is still there.
    Run r;
    r.disk = disk;
    r.play([&] {
        r.open();
        r.to({"World and time", "Build", "Saved builds"});
        CHECK(r.shows("3 things"));
    });
}

// What an older build kept is shorter, and stays.
void olderSettingsOf(uint32_t size) {
    Run r;
    chancla::Saved s;
    std::memcpy(&s, r.disk.data(), sizeof s);
    s.option[1] = 3, s.car[2].model = 0x1111111111111111, s.favourite[0][0] = 77;
    s.bytes = size, s.check = s.sum(size);
    r.disk.assign(reinterpret_cast<uint8_t*>(&s), reinterpret_cast<uint8_t*>(&s) + size);
    r.play([&] {
        CHECK(r.console.logHas("settings are back"));
        r.open();
        r.to({"Spawn a vehicle"}), r.back(); // anything
    });
    const chancla::Saved now = r.kept();
    CHECK(now.option[1] == 3 && now.car[2].model == 0x1111111111111111 && now.favourite[0][0] == 77 && now.build[0].count == 0 && now.look[0].model == 0);
}
void olderSettings() {
    olderSettingsOf(offsetof(chancla::Saved, build)), olderSettingsOf(offsetof(chancla::Saved, moveFavourite)), olderSettingsOf(offsetof(chancla::Saved, pieceFavourite)), olderSettingsOf(offsetof(chancla::Saved, tuning)), olderSettingsOf(offsetof(chancla::Saved, wheel));
}

bool isWholeText(const std::string& t) {
    for (size_t i = 0; i < t.size(); i++) {
        const auto c = static_cast<unsigned char>(t[i]);
        const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : -1;
        if (more < 0) return false;
        for (int k = 0; k < more; k++) if (++i >= t.size() || (static_cast<unsigned char>(t[i]) & 0xc0) != 0x80) return false;
    }
    return true;
}
void french() {
    for (const int look : {Run::panel, Run::deck, Run::list}) {
        Run r(look);
        chancla::Saved s;
        std::memcpy(&s, r.disk.data(), sizeof s);
        s.option[19] = 1, s.seal();
        std::memcpy(r.disk.data(), &s, sizeof s);
        r.play([&] {
            r.drive(), r.open();
            const auto save = [](const std::string& name) { std::ofstream("build/pictures/" + name + ".svg") << world().svg("<use href='#scene'/>"); };
            const int more = look == Run::deck ? right : down;
            r.press(static_cast<uint32_t>(more)), r.press(cross), r.frames(20);
            for (int i = 0; i < 9; i++) r.press(static_cast<uint32_t>(more)), r.frames(6);
            r.press(cross), r.frames(40), save("french-" + std::to_string(look));
            r.back(2);
            for (int i = 0; i < 1; i++) r.press(static_cast<uint32_t>(look == Run::deck ? left : up)), r.frames(6);
            std::set<std::string> seen;
            const auto look_ = [&] { for (const auto& t : world().shownTexts()) if (seen.insert(t).second && !isWholeText(t)) printf("    broken text: %s\n", t.c_str()), CHECK(false); };
            const auto walk = [&] { for (int i = 0; i < 45; i++) r.frames(9), look_(), r.press(down, 2); };
            for (int page = 0; page < 12; page++) {
                for (int i = 0; i < page; i++) r.press(look == Run::deck ? right : down, 2), r.frames(4);
                r.press(cross), r.frames(20), walk();
                if (look == Run::deck) for (int i = 0; i < 30; i++) r.press(right, 2), r.frames(6), look_();
                r.press(circle), r.frames(20);
                for (int i = 0; i < page; i++) r.press(look == Run::deck ? left : up, 2), r.frames(4);
            }
            if (look == Run::panel) {
                CHECK(seen.contains("R\xc3\xa9glages") && seen.contains("Mon v\xc3\xa9hicule") && !seen.contains("Settings") && !seen.contains("My vehicle"));
                CHECK(seen.contains("Vitesse du no clip") || seen.contains("Superpouvoirs"));
            }
            if (look == Run::deck) CHECK(seen.contains("MON V\xc3\x89HICULE") || seen.contains("R\xc3\x89GLAGES"));
        });
    }
}

void otherBodies() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1}), lookTo(0, 14, -2);
        const Handle me = world().player, dog = world().make(3, 0x3333333333333333, {100, 210, World::ground + 1}, 0, 3), poor = world().make(3, 0x3333333333333333, {106, 210, World::ground + 1}, 0, 3);
        r.frames(10), r.open();
        r.to({"Me", "Animations", "Categories"}), r.press(cross), r.frames(20), r.press(cross), r.frames(60);
        CHECK(r.me().clips == 1);
        world().stick[1] = 0, r.frames(60), world().stick[1] = 128;
        CHECK(world().calls[Fact::TasksStop] >= 1);
        r.go({"People", "Possess someone", "Possess who I look at"});
        CHECK(world().player == dog && world().extra(me).isFrozen && world().extra(me).isInvincible);
        const float before = world().place(dog).z;
        r.press(cross), r.frames(150), r.find("Leap"), r.press(cross), r.frames(25);
        CHECK(world().place(dog).z > before + 2);
        r.frames(150), lookTo(-3, 9, -2);
        world().setPlace(dog, {100, 210, World::ground + 1}), world().setPlace(poor, {97, 215, World::ground + 1});
        r.to({"Attack who I look at"});
        CHECK(world().extra(dog).fights == poor);
        r.frames(600);
        CHECK(!world().extra(dog).fights.low);
        r.back(), r.to({"Back to myself"}), r.frames(80);
        CHECK(world().player == me && !world().extra(me).isFrozen && !world().extra(me).isInvincible && world().memory(dog)); // the dog lives on
        // As somebody else a whole outfit is kept, then replaced, then the slot is emptied.
        r.set("Spawn as", -1), r.to({"Categories", "Beach"}), r.press(cross), r.frames(60);
        r.go({"Me", "Clothes", "My looks", "My look 1"}), r.frames(3);
        CHECK(r.shows("kept"));
        const int worn = world().calls[Fact::Wear];
        r.press(cross), r.frames(60);
        CHECK(world().calls[Fact::Wear] == worn + 1);
        r.set("Pressing a kept one", 2), r.find("My look 1"), r.press(cross), r.frames(3);
        CHECK(r.shows("press again")); // not at the first press
        r.press(cross), r.frames(20);
        CHECK(r.shows("free again") && r.shows("Bring it back"));
    });
}

void yourVehicles() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Spawn a vehicle", "Spawn options"});
        r.to({"Spawn inside it", "Delete the previous one"});
        r.back();
        r.to({"By class"});
        r.press(cross), r.frames(20);
        r.press(cross), r.frames(120), r.press(down), r.press(cross), r.frames(120);
        if (!CHECK(world().count(2) == 2)) return;
        r.back(2);
        r.to({"Spawned vehicles"});
        CHECK(r.shows("All, 2"));
        world().setPlace(world().player, {300, 400, World::ground + 1});
        r.to({"Bring it here"});
        for (const Handle h : world().all(2)) CHECK(std::hypot(world().place(h).x - 300, world().place(h).y - 400) < 14);
        r.set("Vehicle god mode", 1);
        for (const Handle h : world().all(2)) CHECK(world().extra(h).isInvincible);
        r.set("Which", 1);
        r.to({"Get in"});
        CHECK(r.me().car.low);
        r.to({"Blow it up"});
        for (const Handle h : world().all(2)) CHECK(!world().extra(h).isDead);
        r.set("Which", 1);
        r.to({"Blow it up", "Delete"});
        CHECK(world().count(2) == 1);
    });
}

void travelling() {
    Run r;
    r.play([&] {
        r.open();
        r.to({"Travel", "Teleport to the waypoint"});
        CHECK(r.shows("set one on the map first"));
        static uint8_t mark[0x200];
        const float at[2] = {1500, -900};
        std::memcpy(mark + 0xd0, at, 8);
        world().var<uint8_t*>(Fact::Waypoint) = mark;
        r.press(cross);
        // Our turn comes in another script of the game each time.
        const auto turns = [&](int n) { for (int i = 0; i < n; i++) world().running = 40 + static_cast<uint32_t>(i) % 7, r.frames(1); world().running = 0; };
        turns(30);
        CHECK(r.me().isFrozen);
        turns(300);
        V p = world().place(world().player);
        CHECK(!r.me().isFrozen && std::abs(p.x - 1500) < 1 && std::abs(p.z - World::ground - 1) < 0.5f);
        r.to({"Go back"});
        r.frames(300);
        p = world().place(world().player);
        CHECK(std::abs(p.x - 100) < 1);
        const Handle car = r.drive(10);
        r.to({"Places"});
        r.find("Landmarks"), r.press(cross), r.frames(20), r.press(cross);
        r.frames(700);
        CHECK(!world().extra(car).isFrozen && std::abs(world().place(car).x - 100) > 100);
        CHECK(world().calls[Fact::LoadAroundEnd] >= 3 && world().calls[Fact::LoadBallEnd] == world().calls[Fact::LoadAroundEnd]);
    });
}

void theWorld() {
    Run r;
    r.play([&] {
        r.open();
        r.go({"World and time", "Sky and sea"});
        r.set("Weather", 1);
        CHECK(world().last[Fact::WeatherSet][0] == 0x614a1f91);
        CHECK(r.shows("9 h")); // the time that it is
        r.set("Hour", -3);
        CHECK(world().var<int>(Fact::Clock) == 6);
        r.to({"Freeze time"});
        r.frames(60);
        CHECK(world().last[Fact::ClockSpeed][0] == 0x7fffffff);
        r.set("Sea level", 3);
        r.frames(100);
        r.go({"World and time"}), r.set("Slow motion", -15);
        r.frames(5);
        CHECK(std::abs(world().gameSpeed - 0.25f) < 0.01f);
        r.go({"World and time", "Streets"});
        r.set("People", -4);
        r.frames(3);
        CHECK(world().last[Fact::PeopleNow][0] == 0);
        for (int i = 0; i < 10; i++) r.traffic(110 + 4.0f * static_cast<float>(i), 220);
        r.to({"Clear the road"});
        r.frames(60);
        CHECK(world().count(2) == 0);
        r.go({"Chaos", "Fun"});
        for (const char* n : {"Fireworks", "Money rain", "Party lights", "Raining bicycles"}) r.to({n});
        r.frames(400);
        CHECK(world().calls[Fact::Explode] > 3 && world().calls[Fact::FxAt] > 3 && world().calls[Fact::LightNow] > 100 && world().count(2) > 1);
        r.go({"Camera"});
        for (int i = 0; i < 6; i++) r.set("Camera", 1), r.frames(80);
        CHECK(world().calls[Fact::CamMake] >= 1);
        r.set("Camera", 1); // free flight: the sticks are the camera's
        world().stick[1] = 0;
        r.frames(60);
        CHECK(world().seenStick[1] == 128 && r.me().isFrozen);
        world().stick[1] = 128;
        r.set("Camera", 1);
        r.frames(5);
        CHECK(!r.me().isFrozen && world().calls[Fact::CamDestroy] == world().calls[Fact::CamMake]);
        r.to({"Picture"});
        r.set("Effect", 3), r.set("Saturation", 4);
    });
    CHECK(world().gameSpeed == 1 && world().last[Fact::ClockSpeed][0] == 5000 && world().calls[Fact::EffectOff] == 1 && world().count(2) == 0);
    CHECK(world().calls[Fact::WeatherFree] == 1);
}

// ---------------------------------------------------------------- the toys

void rampCar() {
    for (const int way : {0, 1})
        for (const bool areTurned : {false, true}) {
            Run r;
            r.play([&] {
                world().rampsAreTurned = areTurned;
                const Handle car = r.drive(28);
                r.open();
                r.to({"Toys", "Ramp car", "Ramp car"});
                r.set("Physics", 1 - way); // 2 is what it starts with
                const auto go = [&](int frames, const std::function<void()>& each = [] {}) {
                    for (int i = 0; i < frames; i++) world().extra(car).velocity.y = 28, r.frames(1), each();
                };
                go(140);
                CHECK(world().count(4) == 1);
                const Handle ramp = world().all(4)[0];
                Extra& e = world().extra(ramp);
                CHECK(e.hasCollision && !e.isFrozen && (way == 0) == (e.attachedTo == car) && (way == 1 || e.isSolidWhenAttached));
                CHECK(world().passes.contains({ramp, car}) && world().passes.size() == 1); // only our own vehicle, and only the ramp
                // The high end is at our bonnet, the lip is at the road, and it goes with us.
                float high, low;
                Handle which;
                V at = world().place(car);
                CHECK(world().rampAt({at.x, at.y + 2.3f, 0}, high, which) && world().rampAt({at.x, at.y + 6.9f, 0}, low, which));
                CHECK(high - World::ground > 1.4f && low - World::ground < 0.2f && low - World::ground > -0.05f);
                std::vector<Handle> hit;
                for (int i = 0; i < 5; i++) hit.push_back(r.traffic(100 + static_cast<float>(i % 3 - 1) * 0.8f, world().place(car).y + 25 + 22 * static_cast<float>(i), 8));
                world().extra(hit[1]).velocity.y = 0, world().extra(hit[1]).isAwake = false; // parked and asleep
                const Handle beside = r.traffic(108, world().place(car).y + 40, 8);
                world().pushed.clear();
                float highest = 0;
                size_t flew = 0;
                std::set<Handle> up_;
                bool wasSlow = false;
                go(500, [&] {
                    wasSlow = wasSlow || world().gameSpeed < 0.5f;
                    for (const Handle h : hit) {
                        const float above = world().place(h).z - World::ground - 0.6f;
                        highest = std::max(highest, above);
                        if (above > 1.4f) up_.insert(h);
                    }
                });
                flew = up_.size();
                for (const Handle h : hit) CHECK(!world().pushed.contains(h)); // nobody was thrown by us
                CHECK(flew == 5 && highest > 2.5f && wasSlow && world().gameSpeed == 1 && std::abs(world().extra(car).velocity.y - 28) < 0.1f);
                CHECK(world().pushed.size() == static_cast<size_t>(way)); // the moving ramp itself, in way 2
                CHECK(world().extra(beside).velocity.z < 1 && world().calls[Fact::CamMake] >= 1 && world().calls[Fact::CamDestroy] == world().calls[Fact::CamMake]);
                r.frames(300);
                CHECK(r.shows("In the air") + r.shows("IN THE AIR") > 0 && r.shows("BEST FLIGHT"));
                // Some help, when it is wanted.
                r.set("Extra push", 3);
                world().setPlace(car, {100, 300, World::ground + 0.6f});
                const Handle helped = r.traffic(100, 330, 8);
                go(200);
                CHECK(world().pushed.contains(helped));
                // From one way to the other and back, and another angle.
                r.set("Physics", 1), r.frames(30);
                CHECK(world().count(4) == 1 && (way == 0) == !world().extra(world().all(4)[0]).attachedTo.low);
                r.set("Physics", 1), r.set("Angle", 1), r.frames(90);
                CHECK(world().count(4) == 1);
                r.find("Ramp car"), r.press(cross);
                r.frames(10);
                CHECK(world().count(4) == 0 && world().passes.empty());
            });
            CHECK(r.kept().record[0] > 5 && r.kept().record[1] > 1);
            CHECK(r.console.logHas("ramp: solid") && r.console.logHas("turned round") == areTurned && r.console.logHas("ramp hit, way " + std::to_string(way + 1)));
        }
}

void rampAtTheBack() {
    for (const bool areBoth : {false, true}) {
        Run r;
        r.play([&] {
            world().rampsAreTurned = areBoth;
            const Handle car = r.drive(20);
            r.open();
            r.to({"Toys", "Ramp car"});
            r.set("Where", areBoth ? 2 : 1);
            if (areBoth) r.set("Physics", -1); // fixed at the front, moving at the back
            r.to({"Ramp car"});
            const auto go = [&](int frames, const std::function<void()>& each = [] {}) {
                for (int i = 0; i < frames; i++) world().extra(car).velocity.y = 20, r.frames(1), each();
            };
            go(220);
            const auto ramps = world().all(4);
            CHECK(ramps.size() == (areBoth ? 2 : 1));
            for (const Handle h : ramps) CHECK(world().passes.contains({h, car}));
            float high, low;
            Handle which, other;
            V at = world().place(car);
            CHECK(world().rampAt({at.x, at.y - 2.3f, 0}, high, which) && world().rampAt({at.x, at.y - 6.7f, 0}, low, which));
            CHECK(high - World::ground > 1.3f && low - World::ground < 0.25f && low - World::ground > -0.05f && !world().extra(which).attachedTo.low);
            CHECK(world().rampAt({at.x, at.y + 2.4f, 0}, high, other) == areBoth);
            // Somebody drives into us from behind.
            const Handle hit = r.traffic(100.3f, at.y - 30, 42);
            world().pushed.clear();
            float highest = 0;
            go(200, [&] { highest = std::max(highest, world().place(hit).z - World::ground - 0.6f); });
            CHECK(highest > 1.4f && !world().pushed.contains(hit));
            if (areBoth) {
                const Handle ahead = r.traffic(100, world().place(car).y + 40, 0);
                highest = 0;
                go(200, [&] { highest = std::max(highest, world().place(ahead).z - World::ground - 0.6f); });
                CHECK(highest > 1.4f && !world().pushed.contains(ahead));
            }
            r.set("Where", areBoth ? 1 : 2), r.frames(90); // to the front only
            CHECK(world().count(4) == 1);
            at = world().place(car);
            CHECK(!world().rampAt({at.x, at.y - 4, 0}, high, which) && world().rampAt({at.x, at.y + 4, 0}, high, which));
            r.frames(40);
            CHECK(world().passes.size() == 1);
            r.find("Ramp car"), r.press(cross), r.frames(10);
            CHECK(world().count(4) == 0 && world().passes.empty());
        });
    }
}

// Should the game give the ramp nothing to hit, it says so instead of doing nothing.
void hollowRamp() {
    Run r;
    r.play([&] {
        world().rampsHaveNoShape = true;
        const Handle car = r.drive(20);
        r.open();
        r.to({"Toys", "Ramp car", "Ramp car"});
        for (int i = 0; i < 300; i++) world().extra(car).velocity.y = 20, r.frames(1);
        for (int i = 0; i < 6; i++) r.traffic(100, world().place(car).y + 20 + 12 * static_cast<float>(i), 4);
        bool wasTold = false;
        for (int i = 0; i < 500; i++) world().extra(car).velocity.y = 20, r.frames(1), wasTold = wasTold || r.shows("R1: not solid. Try another Angle");
        CHECK(wasTold);
    });
    CHECK(r.console.logHas("does not find it"));
}

void otherToys() {
    Run r;
    r.play([&] {
        Handle car = r.drive(15);
        r.open();
        // Rewind
        r.to({"World and time", "Rewind", "Remember"});
        r.find("Rewind now");
        for (int i = 0; i < 300; i++) world().extra(car).velocity = {0, 15, 0}, r.frames(1);
        const float far = world().place(car).y;
        r.press(cross);
        r.frames(80);
        CHECK(world().place(car).y < far - 20);
        r.press(cross);
        r.frames(3);
        CHECK(world().extra(car).velocity.y > 10);
        // Snake
        r.go({"Toys", "Snake"});
        world().setPlace(car, {100, 1000, World::ground + 0.6f});
        std::vector<Handle> wagons;
        for (int i = 0; i < 6; i++) wagons.push_back(r.traffic(103.4f, 1020 + 25 * static_cast<float>(i)));
        for (int i = 0; i < 900; i++) world().extra(car).velocity = {i > 600 ? 6.0f : 0, 14, 0}, r.frames(1);
        CHECK(r.shows("SNAKE"));
        for (const Handle h : wagons) {
            const V a = world().place(h), b = world().place(car);
            CHECK(std::hypot(a.x - b.x, a.y - b.y) < 70);
        }
        r.to({"Snake"});
        for (const Handle h : wagons) world().destroy(h);
        // Time stop
        r.go({"World and time"}), r.find("Time stop");
        world().extra(car).velocity = {}, world().setAngles(car, {0, 0, 0});
        const Handle still = r.traffic(world().place(car).x, world().place(car).y + 14, 9);
        r.press(cross);
        CHECK(world().extra(still).isFrozen);
        for (int i = 0; i < 70; i++) world().extra(car).velocity = {0, 12, 0}, r.frames(1);
        CHECK(world().extra(still).velocity.y == 0 && r.shows("TIME STANDS STILL"));
        r.to({"Time stop"});
        r.frames(2);
        CHECK(!world().extra(still).isFrozen && world().extra(still).velocity.y > 14);
        world().destroy(still);
        r.frames(120);
        r.go({"Toys", "Part the traffic"});
        world().setAngles(car, {0, 0, 0});
        const Handle ahead = r.traffic(world().place(car).x + 0.5f, world().place(car).y + 40);
        for (int i = 0; i < 120; i++) world().extra(car).velocity = {0, 15, 0}, r.frames(1);
        CHECK(std::abs(world().place(ahead).x - world().place(car).x) > 5);
        r.to({"Part the traffic"});
        world().destroy(ahead);
        // Echo
        world().setPlace(car, {300, 300, World::ground + 0.6f});
        r.to({"Echo", "Record, stop"});
        for (int i = 0; i < 200; i++) world().extra(car).velocity = {0, 20, 0}, r.frames(1);
        r.press(cross);
        r.frames(40);
        CHECK(world().count(2) == 2);
        const Handle copy = world().all(2)[1];
        r.frames(60);
        const float y = world().place(copy).y;
        r.frames(30);
        CHECK(world().place(copy).y > y + 3 && std::abs(world().place(copy).x - 300) < 1);
        r.to({"Delete"});
        CHECK(world().count(2) == 1);
        r.back();
        // Dominoes
        world().extra(car).velocity = {};
        r.to({"Dominoes", "Build"});
        r.frames(700);
        CHECK(world().count(2) == 13);
        r.to({"Tip the first"});
        r.frames(900);
        r.to({"Delete"});
        r.frames(30);
        CHECK(world().count(2) == 1);
        r.back();
        r.go({"Games and jobs", "Skipping stone"});
        world().setPlace(car, {5000, 0, World::sea + 6}), world().extra(car).velocity = {0, 45, -2};
        r.frames(700);
        r.to({"Skipping stone"});
        world().sit(world().player, {});
        world().destroy(car);
        world().setPlace(world().player, {100, 200, World::ground + 1});
        // Parade
        for (int i = 0; i < 8; i++) world().make(3, 0x3333333333333333, {100 + static_cast<float>(i % 3), 203 + static_cast<float>(i), World::ground + 1}, 0, 3);
        r.go({"Chaos", "Fun", "Parade"});
        for (int i = 0; i < 400; i++) {
            V p = world().place(world().player);
            p.y += 0.025f, world().setPlace(world().player, p), r.me().velocity = {0, 1.5f, 0};
            r.frames(1);
        }
        r.me().velocity = {};
        r.frames(500);
        CHECK(r.shows("PARADE") && world().calls[Fact::GoTo] > 20 && world().calls[Fact::ClipPlay] > 0);
        r.to({"Parade"});
        // Moments
        r.go({"World and time", "Moments", "Moment 1"});
        world().setPlace(world().player, {900, 900, World::ground + 1}), world().stars = 0;
        r.press(cross);
        r.frames(250);
        CHECK(world().place(world().player).x < 200);
    });
    CHECK(r.kept().moment[0].isUsed == 1 && r.kept().record[3] >= 3 && r.kept().record[5] >= 3);
}

// The whole line falls in one go: nobody hangs on a vehicle that is still held in its place.
void dominoes() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"Toys", "Dominoes", "Build"});
        r.frames(700);
        CHECK(world().count(2) == 13);
        std::vector<Handle> line;
        for (const Handle h : world().all(2)) if (!(h == car)) line.push_back(h);
        std::ranges::sort(line, {}, [&](Handle h) { return world().place(h).y; });
        for (const Handle h : line) CHECK(world().extra(h).isFrozen && world().extra(h).angles.x > 1.5f);
        r.find("Tip the first"), r.press(cross);
        std::vector<int> wentAt(line.size(), -1);
        for (int f = 0; f < 700; f++) {
            for (size_t i = 0; i < line.size(); i++) if (wentAt[i] < 0 && !world().extra(line[i]).isFrozen) wentAt[i] = f;
            r.frames(1);
        }
        int longest = 0;
        for (size_t i = 1; i < line.size(); i++) longest = std::max(longest, wentAt[i] - wentAt[i - 1]);
        printf("      dominoes: %d frames from the first to the last, at most %d for one, %d hanging\n", wentAt.back() - wentAt[0], longest, world().leansOnHeld);
        CHECK(wentAt[0] >= 0 && wentAt.back() > wentAt[0] && longest < 40 && world().leansOnHeld <= 2);
        for (const Handle h : line) CHECK(world().extra(h).angles.x < 0.1f);
        r.find("Delete"), r.press(cross), r.frames(30);
        CHECK(world().count(2) == 1);
    });
}

// Everybody in the tail goes exactly where we went, the right way up, whatever they run into.
void snake() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"Toys", "Snake"});
        std::vector<V> way;
        std::vector<Handle> wagons;
        for (int i = 0; i < 6; i++) wagons.push_back(r.traffic(102.5f, 240 + 30 * static_cast<float>(i)));
        world().setAngles(wagons[2], {0, 0, 1.6f}); // across the road
        float heading = 0, worst = 0, worstTurn = 0;
        const auto go = [&](int frames, float speed, float wheel, bool isLooked) {
            for (int i = 0; i < frames; i++) {
                heading += wheel * 0.016f;
                world().setAngles(car, {0, 0, heading}), world().extra(car).velocity = {-std::sin(heading) * speed, std::cos(heading) * speed, 0};
                way.push_back(world().place(car));
                r.frames(1);
                if (!isLooked) continue;
                for (const Handle h : wagons) {
                    const V p = world().place(h);
                    size_t best = 0;
                    float far = 1e9f;
                    for (size_t k = 0; k < way.size(); k++) if (const float d = std::hypot(way[k].x - p.x, way[k].y - p.y); d < far) far = d, best = k;
                    worst = std::max(worst, far);
                    if (best == 0 || best + 1 >= way.size()) continue;
                    const float to = std::atan2(-(way[best + 1].x - way[best - 1].x), way[best + 1].y - way[best - 1].y);
                    const V a = world().extra(h).angles;
                    worstTurn = std::max({worstTurn, std::abs(std::remainder(a.z - to, 6.2831853f)), std::abs(a.x), std::abs(a.y)});
                }
            }
        };
        go(900, 15, 0, false);
        CHECK(r.shows("SNAKE"));
        for (const Handle h : wagons) CHECK(world().extra(h).isInvincible && world().passes.contains({car, h}));
        go(200, 20, 0.5f, true), go(200, 20, -0.6f, true);
        // Something throws one of them.
        world().extra(wagons[3]).velocity = {9, 0, 6}, world().setAngles(wagons[3], {0.4f, 1.5f, 2});
        go(4, 20, 0, false), go(150, 25, 0.3f, true);
        printf("      snake: at most %.2f m beside the way, %.2f rad off\n", worst, worstTurn);
        CHECK(worst < 0.5f && worstTurn < 0.2f);
        // None inside another.
        for (const Handle a : wagons) for (const Handle b : wagons) if (!(a == b)) CHECK(std::hypot(world().place(a).x - world().place(b).x, world().place(a).y - world().place(b).y) > 4);
        // Back on the same way.
        world().extra(car).velocity = {};
        const float before = heading;
        for (int i = 0; i < 120; i++) world().extra(car).velocity = {std::sin(before) * 5, -std::cos(before) * 5, 0}, r.frames(1);
        for (const Handle h : wagons) CHECK(std::abs(world().extra(h).angles.x) < 0.1f && std::hypot(world().place(h).x - world().place(car).x, world().place(h).y - world().place(car).y) > 4);
        r.find("Snake"), r.press(cross), r.frames(5);
        for (const Handle h : wagons) CHECK(!world().extra(h).isInvincible);
        CHECK(world().passes.empty());
    });
    CHECK(r.kept().record[5] == 6);
}

void hugeRamp() {
    for (const bool areTurned : {false, true}) {
        Run r;
        r.play([&] {
            world().rampsAreTurned = areTurned;
            const Handle car = r.drive();
            r.open();
            r.to({"Toys", "Huge ramp", "Put it in front of me"});
            r.frames(400);
            CHECK(world().count(4) == 30);
            for (const Handle h : world().all(4)) CHECK(world().extra(h).isFrozen);
            // The surface has no steps and no holes, and gets steeper.
            const auto look = [&](float x, float from) {
                float last = World::ground, highest = 0, step = 0;
                int holes = 0;
                for (float y = from; y < from + 48; y += 0.1f) {
                    float up;
                    Handle which;
                    if (!world().rampAt({x, y, 0}, up, which)) { holes++; continue; }
                    step = std::max(step, std::abs(up - last)), last = up, highest = std::max(highest, up);
                }
                printf("      huge ramp: %.1f m high, steps of at most %.2f m, %d holes\n", highest - World::ground, step, holes);
                CHECK(step < 0.15f && holes < 14 && highest > World::ground + 12);
            };
            const V at = world().place(car);
            for (const float x : {97.5f, 100.0f, 102.5f}) look(x, at.y + 22.2f);
            world().extra(car).velocity = {0, 12, 0};
            float fastest = 0, top = 0;
            for (int i = 0; i < 900; i++) {
                r.frames(1);
                const V v = world().extra(car).velocity;
                if (world().place(car).z < World::ground + 1) world().extra(car).velocity = {0, std::max(v.y, 12.0f), v.z};
                fastest = std::max(fastest, v.y), top = std::max(top, world().place(car).z);
            }
            printf("      huge ramp: fastest %.1f m/s, up to %.1f m\n", fastest, top - World::ground);
            CHECK(fastest > 20 && fastest < 60 && top > World::ground + 15);
            // Again somewhere else: the same pieces, at once. Then a smaller one, and away.
            const int made = world().calls[Fact::ThingMake];
            world().setPlace(car, {600, 600, World::ground + 0.6f}), world().setAngles(car, {0, 0, 0}), world().extra(car).velocity = {};
            r.frames(5);
            r.find("Put it in front of me"), r.press(cross), r.frames(3);
            CHECK(world().count(4) == 30 && world().calls[Fact::ThingMake] == made);
            look(600, 622.2f);
            r.set("Size", 2), r.find("Put it in front of me"), r.press(cross), r.frames(60);
            CHECK(world().count(4) == 18);
            r.find("Delete"), r.press(cross), r.frames(30);
            CHECK(world().count(4) == 0);
        });
        CHECK(r.kept().record[8] > 30);
        CHECK(r.console.logHas("huge ramp: rises"));
    }
}

// ---- what came with build 7

// The ring is round, nothing sticks into the way, and the vehicle comes out beside the way in.
void looping() {
    for (const bool areTurned : {false, true}) {
        Run r;
        r.play([&] {
            world().rampsAreTurned = areTurned;
            const Handle car = r.drive();
            r.open();
            r.to({"Toys", "Looping", "Put it in front of me"});
            r.frames(700);
            const auto pieces = world().all(4);
            CHECK(pieces.size() == 50);
            constexpr float radius = 10;
            const V at = world().place(car);
            const float startY = at.y + 26, startX = at.x;
            float nearest = 1e9f, farthest = 0, slip = 0;
            for (const Handle h : pieces) {
                CHECK(world().extra(h).isFrozen);
                const auto* m = reinterpret_cast<const float*>(world().memory(h) + 0x40);
                const V p = world().place(h);
                for (int k = 0; k <= 10; k++) {
                    const float y = -2.5f + 0.5f * static_cast<float>(k), z = 1.8f * (areTurned ? 1 - static_cast<float>(k) / 10 : static_cast<float>(k) / 10);
                    const float wy = p.y + m[5] * y + m[9] * z, wz = p.z + m[6] * y + m[10] * z, wx = p.x + m[4] * y + m[8] * z;
                    const float d = std::hypot(wy - startY, wz - (World::ground + radius));
                    nearest = std::min(nearest, d);
                    if (k == 5) farthest = std::max(farthest, d);
                    slip = std::max(slip, std::abs(wx - startX));
                }
            }
            printf("      looping: %zu pieces, their middles at most %.2f m and nothing nearer than %.2f m from the middle\n", pieces.size(), farthest, nearest);
            CHECK(nearest > radius - 0.1f && farthest < radius + 0.15f && slip < 9);
            // Through it, from standing.
            world().extra(car).velocity = {0, 9, 0};
            float top = 0, inTop = 0, worst = 0;
            bool wasOver = false;
            for (int i = 0; i < 500; i++) {
                if (top == 0 && world().place(car).y < startY - 3) world().extra(car).velocity.y = std::max(world().extra(car).velocity.y, 9.0f);
                r.frames(1);
                const V p = world().place(car);
                if (p.z > World::ground + 2) {
                    worst = std::max(worst, std::abs(std::hypot(p.y - startY, p.z - (World::ground + radius)) - (radius - 0.63f)));
                    CHECK(!world().passes.empty());
                }
                if (p.z > top) top = p.z, inTop = reinterpret_cast<const float*>(world().memory(car) + 0x60)[2];
                if (r.shows("LOOPING") && p.z < World::ground + 1 && top > World::ground + 15) wasOver = true;
            }
            const V p = world().place(car);
            printf("      looping: up to %.1f m, up side there %.2f, at most %.2f m off the way, out %.1f m beside, at %.0f m\n", top - World::ground, inTop, worst, p.x - startX, p.y - startY);
            CHECK(wasOver && top > World::ground + 18 && inTop < -0.97f && worst < 0.4f && p.x > startX + 6 && p.y > startY + 20);
            const V a = world().extra(car).angles;
            CHECK(std::abs(std::remainder(a.x, 6.2831853f)) < 0.1f && std::abs(std::remainder(a.y, 6.2831853f)) < 0.1f && world().passes.empty());
            // Another size at another place, then only with physics, then away.
            const int made = world().calls[Fact::ThingMake];
            world().setPlace(car, {600, 600, World::ground + 0.6f}), world().setAngles(car, {0, 0, 0}), world().extra(car).velocity = {}, world().extra(car).spin = {};
            r.set("Size", 2), r.find("Put it in front of me"), r.press(cross), r.frames(5);
            CHECK(world().calls[Fact::ThingMake] == made && world().count(4) == 50);
            r.find("Lead me through"), r.press(cross);
            for (int i = 0; i < 200; i++) world().extra(car).velocity.y = 20, r.frames(1);
            CHECK(world().passes.empty());
            r.find("Delete"), r.press(cross), r.frames(30);
            CHECK(world().count(4) == 0);
        });
    }
}

void gravityGun() {
    Run r;
    r.play([&] {
        const Handle car = r.traffic(100, 225);
        const Handle man = world().make(3, 0x3333333333333333, {120, 200, World::ground + 1}, 0, 3);
        r.open();
        r.to({"Toys", "Gravity gun", "Gravity gun"});
        r.press(circle, 80), r.frames(60); // closed: the menu needs neither L2 nor R2
        const auto hold = [&](uint32_t buttons, int frames) { world().buttons = buttons, r.frames(frames); };
        world().var<V>(Fact::CameraAhead) = {0, 1, 0, 0};
        hold(r2, 5);
        CHECK(world().seenByGame & r2); // it is the game's, as long as nothing hangs there
        hold(0, 5), hold(l2, 120);
        V p = world().place(car);
        printf("      gravity gun: hangs %.1f m away, %.1f m up\n", p.y - 200, p.z - World::ground);
        CHECK(p.y < 216 && p.y > 205 && p.z > World::ground + 1.2f);
        // It follows the look.
        world().var<V>(Fact::CameraAhead) = {0.7071f, 0.7071f, 0, 0};
        hold(l2, 90);
        p = world().place(car);
        CHECK(p.x > 104 && p.y > 203);
        world().var<V>(Fact::CameraAhead) = {0, 1, 0, 0};
        hold(l2, 90), hold(l2 | r2, 2);
        CHECK(!(world().seenByGame & r2) && world().extra(car).velocity.y > 50);
        hold(l2, 60);
        CHECK(world().place(car).y > 230); // the next one only after L2 was let go
        hold(0, 10);
        // Somebody on their feet, a little beside the middle of the screen.
        world().var<V>(Fact::CameraAhead) = {0.976f, 0.195f, -0.098f, 0};
        hold(l2, 100);
        CHECK(world().extra(man).hasFallen && world().place(man).z > World::ground + 1.05f && std::hypot(world().place(man).x - 100, world().place(man).y - 200) < 16);
        hold(0, 10);
        CHECK(std::abs(world().extra(man).velocity.x) < 13);
        hold(0, 60);
        // They got up in the air: limp again. And a driver in the middle of the screen brings the vehicle.
        hold(l2, 60), world().extra(man).hasFallen = false, hold(l2, 60), CHECK(world().extra(man).hasFallen), hold(0, 60);
        const Handle full = r.traffic(100, 220), driver = world().make(3, 0x3333333333333333, {100, 220, World::ground + 1}, 0, 3);
        world().sit(driver, full), world().setPlace(driver, {100, 219.5f, World::ground + 1});
        world().var<V>(Fact::CameraAhead) = {0, 1, 0, 0}, world().setPlace(car, {300, 300, World::ground});
        hold(l2, 100), CHECK(world().place(full).z > World::ground + 1.2f && !world().extra(driver).hasFallen), hold(0, 10);
        world().setPlace(full, {300, 320, World::ground}), world().setPlace(man, {112, 202.5f, World::ground + 1}), world().destroy(driver);
        world().var<V>(Fact::CameraAhead) = {0.976f, 0.195f, -0.098f, 0};
        // Gone while it hangs there.
        hold(l2, 60), world().destroy(man), hold(l2, 10), hold(l2 | r2, 5);
        CHECK(world().seenByGame & r2);
        hold(0, 5);
        CHECK(!r.me().isFrozen);
    });
}

void tornado() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        std::vector<Handle> cars, people;
        for (int i = 0; i < 10; i++) cars.push_back(r.traffic(75 + 6 * static_cast<float>(i), 240 + 3 * static_cast<float>(i % 3)));
        for (int i = 0; i < 6; i++) people.push_back(world().make(3, 0x3333333333333333, {92 + 3 * static_cast<float>(i), 242, World::ground + 1}, 0, 3));
        r.open();
        r.to({"Toys", "Tornado"});
        r.set("Where it goes", 2), r.to({"Tornado"});
        std::map<Handle, float> top;
        float mine = 0, fastest = 0;
        for (int i = 0; i < 1500; i++) {
            r.frames(1);
            for (const auto* list : {&cars, &people}) for (const Handle h : *list) {
                top[h] = std::max(top[h], world().place(h).z - World::ground);
                const V v = world().extra(h).velocity;
                fastest = std::max(fastest, std::hypot(v.x, v.y, v.z));
            }
            mine = std::max(mine, world().place(car).z - World::ground);
        }
        const auto high = [&](const std::vector<Handle>& list) { return std::ranges::count_if(list, [&](Handle h) { return top[h] > 25; }); };
        printf("      tornado: %td of 10 cars and %td of 6 people went up more than 25 m, at most %.0f m/s, %d things show it\n", high(cars), high(people), fastest, world().count(4));
        CHECK(high(cars) >= 8 && high(people) >= 5 && fastest < 60 && mine < 1 && r.shows("TORNADO"));
        CHECK(world().count(4) == 32 && world().calls[Fact::WeatherSet] == 1);
        for (const Handle h : world().all(4)) CHECK(!world().extra(h).hasCollision && world().place(h).z >= World::ground);
        // With us, and we are not safe from it any more.
        r.set("Where it goes", 1), r.find("Takes me too"), r.press(cross);
        for (int i = 0; i < 1500; i++) r.frames(1), mine = std::max(mine, world().place(car).z - World::ground);
        CHECK(mine > 15);
        r.find("Tornado"), r.press(cross), r.frames(40);
        CHECK(world().count(4) == 0 && world().calls[Fact::WeatherFree] == 1);
    });
}

void bowlingRules() {
    const auto play = [](std::initializer_list<int> rolls) {
        chancla::Bowling b;
        for (const int p : rolls) CHECK(!b.isOver()), b.add(p);
        CHECK(b.isOver());
        return b.total();
    };
    CHECK(play({10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10}) == 300);
    CHECK(play({5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}) == 150);
    CHECK(play({9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0, 9, 0}) == 90);
    CHECK(play({10, 7, 3, 9, 0, 10, 0, 8, 8, 2, 0, 6, 10, 10, 10, 8, 1}) == 167);
    CHECK(play({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 4}) == 14);
    chancla::Bowling b;
    CHECK(!b.add(4) && b.frame() == 1 && b.add(6) && b.isSpare() && !b.isStrike() && b.frame() == 2 && b.add(10) && b.isStrike());
    CHECK(!b.add(0) && b.add(10) && b.isSpare() && !b.isStrike()); // ten with the second throw
}

void bowling() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"Games and jobs", "Car bowling", "Set up the pins"});
        r.frames(700);
        std::vector<Handle> pins;
        for (const Handle h : world().all(2)) if (!(h == car)) pins.push_back(h);
        CHECK(pins.size() == 10);
        const auto standing = [&] { return std::ranges::count_if(pins, [](Handle h) { return world().extra(h).isFrozen && world().extra(h).angles.x > 1.5f; }); };
        CHECK(standing() == 10);
        const float first = std::ranges::min(pins, {}, [](Handle h) { return world().place(h).y; }).low ? world().place(std::ranges::min(pins, {}, [](Handle h) { return world().place(h).y; })).y : 0;
        const auto roll = [&](float x, float speed) {
            world().setPlace(car, {x, first - 45, World::ground + 0.6f}), world().setAngles(car, {0, 0, 0}), world().extra(car).spin = {};
            for (int i = 0; i < 420; i++) {
                if (world().place(car).y < first + 40) world().extra(car).velocity = {0, speed, 0}; else world().extra(car).velocity = {};
                r.frames(1);
            }
        };
        // Beside them: nobody falls. Then through the middle.
        roll(118, 25);
        CHECK(standing() == 10 && r.shows("1 of 10"));
        const int hung = world().leansOnHeld;
        roll(100.4f, 25);
        r.frames(60);
        CHECK(world().leansOnHeld - hung <= 3 && r.shows("2 of 10") && standing() == 10); // set up again
        // A strike, by a vehicle that somebody threw.
        world().setPlace(car, {100, first - 60, World::ground + 0.6f}), world().extra(car).velocity = {};
        r.frames(60);
        const Handle ball = r.traffic(100.3f, first - 40);
        for (int i = 0; i < 180; i++) world().extra(ball).velocity = {0, 22, 0}, r.frames(1);
        CHECK(standing() < 10);
        r.frames(260);
        CHECK(standing() + std::ranges::count_if(pins, [](Handle h) { return world().extra(h).isFrozen && world().extra(h).angles.x < 0.1f; }) == 10);
        world().destroy(ball);
        // Once more: the same ten, at once.
        const int made = world().calls[Fact::CarMake];
        world().setPlace(car, {400, 500, World::ground + 0.6f}), r.frames(5);
        r.find("Set up the pins"), r.press(cross), r.frames(5);
        CHECK(world().calls[Fact::CarMake] == made && standing() == 10 && world().place(pins[0]).y > 540);
        r.find("Delete"), r.press(cross), r.frames(30);
        CHECK(world().count(2) == 1);
    });
}

// On foot, near the pins, with the gravity gun: each throw counts, the pins stand up again and the ball comes back.
// Also when something that was held cannot be pushed at once.
void bowlingByHand() {
    for (const int late : {0, 4}) {
        Run r;
        r.play([&] {
            world().freesAfter = late;
            r.open();
            r.to({"Toys", "Gravity gun", "Gravity gun"}), r.press(circle), r.frames(10);
            r.go({"Games and jobs", "Car bowling", "Set up the pins"});
            r.frames(700);
            std::vector<Handle> pins = world().all(2);
            CHECK(pins.size() == 10);
            const auto standing = [&] { return std::ranges::count_if(pins, [](Handle h) { return world().extra(h).isFrozen && world().extra(h).angles.x > 1.5f; }); };
            CHECK(standing() == 10);
            const float first = world().place(std::ranges::min(pins, {}, [](Handle h) { return world().place(h).y; })).y;
            r.press(circle, 80), r.frames(60);
            const auto hold = [&](uint32_t buttons, int frames) { world().buttons = buttons, r.frames(frames); };
            const Handle ball = r.traffic(100, first - 30);
            world().var<V>(Fact::CameraAhead) = {0, 1, 0, 0};
            for (int i = 0; i < 3; i++) {
                world().setPlace(world().player, {100, first - 40, World::ground + 1}), world().setPlace(ball, {100, first - 30, World::ground + 0.6f});
                world().setAngles(ball, {0, 0, 0}), world().extra(ball).velocity = world().extra(ball).spin = {};
                hold(0, 10), hold(l2, 60);
                world().setPlace(world().player, {100, first - 14, World::ground + 1});
                hold(l2, 40);
                const auto before = standing();
                hold(l2 | r2, 2), hold(0, 60);
                printf("      by hand, late %d: throw %d, %d stood, %d stand\n", late, i + 1, static_cast<int>(before), static_cast<int>(standing()));
                CHECK(standing() < before);
                r.frames(330);
                const auto parked = std::ranges::count_if(pins, [](Handle h) { return world().extra(h).isFrozen && world().extra(h).angles.x < 0.1f; });
                CHECK(standing() + parked == 10 && standing() > 0);
                CHECK(std::hypot(world().place(ball).x - 100, world().place(ball).y - (first + 5)) > 9);
            }
            CHECK(!r.shows("1 of 10"));
        });
    }
}

void flyingCar() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(10);
        r.open();
        r.to({"Toys", "Flying car", "Flying car"});
        r.press(circle, 80), r.frames(60);
        const auto stick = [&](int x, int y, uint32_t buttons, int frames) {
            world().stick[0] = static_cast<uint8_t>(x), world().stick[1] = static_cast<uint8_t>(y), world().buttons = buttons;
            r.frames(frames);
        };
        const auto up_ = [&] { return world().place(car).z - World::ground - 0.6f; };
        const auto speed = [&] { const V v = world().extra(car).velocity; return std::hypot(v.x, v.y); };
        CHECK(up_() > 1); // off the ground by itself, the first time
        stick(128, 255, r2, 300);
        const float high = up_(), fast = speed();
        printf("      flying car: after 5 s %.0f m up, %.0f km/h, nose %.2f\n", high, fast * 3.6f, world().extra(car).angles.x);
        CHECK(high > 30 && fast > 30 && fast < 71 && world().extra(car).angles.x > 0.4f);
        // Level, then a turn to the right.
        stick(128, 128, r2, 120);
        const float level = up_();
        stick(128, 128, r2, 120);
        CHECK(std::abs(up_() - level) < 4 && std::abs(world().extra(car).angles.x) < 0.1f);
        const float before = world().extra(car).angles.z;
        stick(255, 128, r2, 60);
        printf("      flying car: turned %.2f, leans %.2f\n", world().extra(car).angles.z - before, world().extra(car).angles.y);
        CHECK(world().extra(car).angles.z < before - 0.5f && world().extra(car).angles.y > 0.3f);
        const V v = world().extra(car).velocity;
        const float to = std::atan2(-v.x, v.y);
        CHECK(std::abs(std::remainder(to - world().extra(car).angles.z, 6.2831853f)) < 0.35f);
        // Thrown off: it finds back.
        world().setAngles(car, {1, 2.5f, world().extra(car).angles.z}), world().extra(car).velocity = {3, 3, -5};
        stick(128, 128, 0, 200);
        CHECK(std::abs(world().extra(car).angles.y) < 0.15f && std::abs(world().extra(car).angles.x) < 0.15f);
        // Without anything it hangs there. L2 stops it, the stick lets it down.
        stick(128, 128, l2, 90), stick(128, 128, 0, 200);
        const float still = up_();
        stick(128, 128, 0, 100);
        CHECK(std::abs(up_() - still) < 1.5f && speed() < 14);
        stick(128, 0, 0, 1500);
        CHECK(up_() < 0.3f);
        // On its wheels it is the game's, until the stick is pulled again.
        stick(128, 128, 0, 60), world().extra(car).velocity = {0, 7, 0}, stick(128, 128, 0, 60);
        CHECK(up_() < 0.1f && world().extra(car).velocity.y > 5);
        stick(128, 255, 0, 90);
        CHECK(up_() > 2);
        // Out of it in the air: it falls.
        world().sit(world().player, {}), world().setPlace(world().player, {900, 900, World::ground + 1});
        stick(128, 128, 0, 200);
        CHECK(up_() < 0.1f);
    });
}

void superpowers() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        lookTo(0, 1, 0);
        const auto me = [] { return world().place(world().player); };
        const auto stick = [](int x, int y) { world().stick[0] = static_cast<uint8_t>(x), world().stick[1] = static_cast<uint8_t>(y); };
        r.open();
        r.to({"Me", "Superpowers", "No clip"});
        // Through a wall and through the ground, and nothing of it reaches the weapon.
        world().wallAt = 205, world().wallTop = 60;
        stick(128, 0), r.frames(60);
        CHECK(me().y > 220 && r.me().isFrozen);
        world().stick[4] = 255, world().buttons = l2, r.frames(40);
        CHECK(me().z < World::ground - 5 && !(world().seenByGame & l2));
        world().stick[4] = 0, world().stick[5] = 255, world().buttons = r2, r.frames(120);
        CHECK(me().z > World::ground + 20);
        world().stick[5] = 0, world().buttons = 0, stick(128, 128), r.frames(5);
        r.to({"No clip"}), r.frames(200);
        CHECK(!r.me().isFrozen && me().z < World::ground + 1.1f);

        // Flying: where one looks, stopped by a wall, down on the ground again.
        world().wallAt = 1e9f, world().setPlace(world().player, {100, 200, World::ground + 1}), r.frames(3);
        r.to({"Fly"});
        r.back(5);
        world().buttons = cross, r.frames(40), world().buttons = 0;
        CHECK(me().z > World::ground + 2);
        lookTo(0, 1, 0.5f), stick(128, 0), r.frames(120);
        const V high = me();
        CHECK(high.y > 240 && high.z > World::ground + 25 && r.me().flags[1049]);
        lookTo(0, 1, 0), world().wallAt = high.y + 20, world().wallTop = 500, r.frames(120);
        CHECK(me().y < world().wallAt && me().y > high.y + 10);
        stick(128, 128), r.frames(60);
        const V still = me();
        r.frames(60);
        CHECK(std::hypot(me().y - still.y, me().z - still.z) < 1); // it stays up there
        world().buttons = circle, r.frames(400), world().buttons = 0, r.frames(20);
        CHECK(me().z < World::ground + 1.2f && !r.me().flags[1049]);

        r.open(), r.to({"Me", "Superpowers", "Fly", "Jetpack"}), r.back(5);
        world().wallAt = 1e9f;
        world().buttons = cross, r.frames(150), world().buttons = 0;
        const float top = me().z;
        CHECK(top > World::ground + 12);
        r.frames(500);
        CHECK(me().z < World::ground + 1.2f);

        r.open(), r.to({"Me", "Superpowers", "Jetpack", "Wingsuit"}), r.back(5);
        const V from = {100, 200, World::ground + 120};
        world().setPlace(world().player, from), r.me().velocity = {}, lookTo(0, 1, -0.2f), r.frames(400);
        const float far = me().y - from.y;
        r.frames(1500);
        printf("      wingsuit: %.0f m after 6.4 s, %.0f m in all from 120 m\n", far, me().y - from.y);
        CHECK(far > 80 && me().z < World::ground + 1.2f && me().y - from.y > 200 && me().y - from.y < 1200);

        r.open(), r.to({"Me", "Superpowers", "Wingsuit", "Run up walls"}), r.back(5);
        world().setPlace(world().player, {100, 200, World::ground + 1}), r.frames(5);
        world().wallAt = 200.8f, world().wallTop = World::ground + 15, stick(128, 0);
        world().buttons = cross, r.frames(3), world().buttons = 0;
        float highest = 0;
        for (int i = 0; i < 260; i++) r.frames(1), highest = std::max(highest, me().z);
        CHECK(highest > World::ground + 14 && me().y > 201); // over the top
        stick(128, 128), world().wallAt = 1e9f, r.frames(200);

        // A blow: the game takes health, and off they go.
        r.me().velocity = {}, world().setPlace(world().player, {100, 200, World::ground + 1});
        const Handle poor = world().make(3, 0x3333333333333333, {100, 201.2f, World::ground + 1}, 0, 3), other = world().make(3, 0x3333333333333333, {101.5f, 200, World::ground + 1}, 0, 3);
        r.open(), r.to({"Me", "Superpowers", "Run up walls"}), r.set("Super punch", 6), r.frames(5);
        world().extra(poor).health -= 10, r.frames(60);
        CHECK(world().place(poor).y > 212 && world().place(other).y < 201);

        const Handle car = r.traffic(100, 215), behind = r.traffic(100, 185);
        r.to({"Shout"}), r.frames(60);
        CHECK(world().place(car).y > 225 && world().place(behind).y == 185);
        const Handle target = world().make(3, 0x3333333333333333, {100, 230, World::ground + 1}, 0, 3);
        r.to({"Heat vision"}), lookTo(0, 1, -0.05f), world().buttons = l2, r.frames(40), world().buttons = 0;
        CHECK(world().extra(target).isBurning && !world().extra(behind).isBurning);
    });
}

void convoy() {
    for (const int way : {0, 1, 2}) { // they chase, they escort, or neither works
        const bool works = way < 2;
        Run r;
        const int people = world().count(3);
        r.play([&] {
            world().followingWorks = works, world().chaseWorks = way == 0;
            const Handle car = r.drive();
            const auto others = [&] {
                std::vector<Handle> list;
                for (const Handle h : world().all(2)) if (!(h == car)) list.push_back(h);
                return list;
            };
            const auto apart = [](Handle a, Handle b) { const V p = world().place(a), q = world().place(b); return std::hypot(p.x - q.x, p.y - q.y); };
            r.open();
            r.to({"Spawn a vehicle", "Convoy", "Call the convoy"}), r.frames(400);
            CHECK(world().count(2) == 4 && world().count(3) == people + 3);
            const int pushes = world().calls[Fact::SetVelocity], moves = world().calls[Fact::SetPlace];
            // From standing to 45 m/s, then hard on the brakes: they keep up, and none runs into the player.
            float speed = 0, farthest = 0, closest = 1e9f;
            const auto go = [&](int frames, float to) {
                for (int i = 0; i < frames; i++) {
                    speed += std::clamp(to - speed, -0.2f, 0.1f), world().extra(car).velocity = {0, speed, 0};
                    r.frames(1);
                    for (const Handle h : others()) farthest = std::max(farthest, apart(h, car)), closest = std::min(closest, apart(h, car));
                }
            };
            const float top[] = {45, 35, 22};
            go(400, 20), go(700, top[way]), go(way ? 900 : 400, 0);
            printf("      convoy: %.1f to %.1f m away\n", closest, farthest);
            CHECK(farthest < (way == 0 ? 60 : way == 1 ? 110 : 185) && closest > 5); // it takes a while to see that escorting does not work
            // They really drive: nobody pushes or moves them.
            CHECK(world().calls[Fact::SetVelocity] == pushes && world().calls[Fact::SetPlace] == moves);
            if (works) {
                CHECK(way ? world().last[Fact::DriveEscort][8] == 0x510217 : world().last[Fact::DriveChase][4] == 0x51b7b && !world().calls[Fact::DriveEscort]);
                // In a row: each one behind another, and only the first behind the player.
                std::vector<Handle> fronts;
                for (const Handle h : others()) fronts.push_back(world().extra(h).follows);
                CHECK(std::ranges::count(fronts, car) == 1 && !(fronts[0] == fronts[1]) && !(fronts[1] == fronts[2]) && !(fronts[0] == fronts[2]));
            }
            // On foot they brake, and do not roll on to where they were sent last.
            world().sit(world().player, {}), r.frames(100);
            CHECK(world().calls[Fact::DriveBrake] == 3);
            for (const Handle h : others()) CHECK(world().extra(h).pace == 0);
            world().sit(world().player, car), r.frames(60);
            // Everybody goes: the drivers, and those who rode along with the police.
            r.to({"Police backup"}), r.frames(500);
            CHECK(world().count(2) == 6 && world().count(3) == people + 7);
            r.to({"Delete"}), r.frames(60);
            CHECK(world().count(2) == 1 && world().count(3) == people);
        });
        CHECK(world().count(3) == people && r.console.logHas("escorting does not work") == !works && r.console.logHas("a chase does not work") == (way > 0));
    }
}

void autopilot() {
    for (const bool works : {true, false}) {
        Run r;
        r.play([&] {
            world().autopilotWorks = works;
            const Handle car = r.drive(10);
            const auto last = [](Fact f, int i) { return static_cast<int>(world().last[f][static_cast<size_t>(i)]); };
            const auto number = [](Fact f, int i) { return std::bit_cast<float>(static_cast<uint32_t>(world().last[f][static_cast<size_t>(i)])); };
            const auto move = [&](int frames, float speed) { for (int i = 0; i < frames; i++) world().extra(car).velocity = {0, speed, 0}, r.frames(1); };
            r.open();
            r.to({"My vehicle", "Autopilot"}), r.set("How it drives", 1);
            const auto near_ = [](float a, float b) { return std::abs(a - b) < 0.01f; };
            const int pushes = world().calls[Fact::SetVelocity];
            // Reckless without a place to go to: the order that the other one flees with, and no route in it.
            r.to({"Just drive"}), move(30, 20);
            CHECK(last(Fact::DriveAuto, 2) == 4 && last(Fact::DriveAuto, 6) == 0x199003 && near_(number(Fact::DriveAuto, 5), 400 / 3.6f) && world().calls[Fact::DriveAround] == 0);
            CHECK(!works || !(world().fleeStyle(2) & 0x4000000));
            // Where the game does not take it, the driver is told.
            if (!works) move(500, 20), CHECK(last(Fact::DriveAround, 5) == 0x40389204 && number(Fact::DriveAround, 4) == 62);
            r.set("How it drives", -1), move(30, 10);
            CHECK(last(Fact::DriveAround, 5) == 0x199003 && number(Fact::DriveAround, 4) == 35);
            // Calm waits at a light. Reckless does not stand around.
            const int backed = world().calls[Fact::DriveBrake];
            move(600, 0);
            CHECK(world().calls[Fact::DriveBrake] == backed);
            r.set("How it drives", 1), move(600, 0);
            CHECK(world().calls[Fact::DriveBrake] > backed && last(Fact::DriveBrake, 4) == 3);
            // The driver does not get going: from then on the plainer way of driving, until the next trip.
            const int told = world().calls[Fact::DriveAround];
            move(1300, 3);
            CHECK(works ? world().calls[Fact::DriveAround] == told : last(Fact::DriveAround, 5) == 0x180036);
            r.to({"Just drive"}), move(works ? 60 : 500, 20);
            CHECK(world().extra(car).isAuto == works && (works || last(Fact::DriveAround, 5) == 0x40389204));
            // It pushes somebody who does not go: back, then around on the other side, then as before.
            move(60, 20);
            {
                const V me = world().place(car);
                const Handle block = r.traffic(me.x, me.y + 6.5f);
                const int before = world().calls[Fact::DriveBrake];
                const auto push = [&](int frames) { for (int i = 0; i < frames; i++) world().setPlace(block, {me.x, world().place(car).y + 6.5f, me.z}), world().extra(car).velocity = world().extra(block).velocity = {0, 2, 0}, r.frames(1); };
                push(40);
                CHECK(world().calls[Fact::DriveBrake] == before);
                push(60);
                CHECK(world().calls[Fact::DriveBrake] == before + 1);
                world().setPlace(block, {me.x + 300, me.y, me.z}), move(520, 20);
                CHECK(world().extra(car).isAuto == works && world().calls[Fact::DriveBrake] == before + 1);
            }
            // The player takes over.
            world().stick[0] = 255, r.frames(5), world().stick[0] = 128;
            const int asked = world().calls[Fact::DriveAround];
            move(500, 0);
            CHECK(world().calls[Fact::TasksStop] >= 1 && world().calls[Fact::DriveAround] == asked);

            // To a place: the vehicle gets the order that it has with the other one at the wheel.
            static uint8_t mark[0x200];
            const V at = world().place(car);
            const float to[2] = {at.x, at.y + 6000};
            std::memcpy(mark + 0xd0, to, 8), world().var<uint8_t*>(Fact::Waypoint) = mark;
            const bool isSeen = world().version.rows[static_cast<uint32_t>(Fact::CarMind)].address != 0;
            r.to({"Drive me to the waypoint"}), move(10, 20);
            if (isSeen && works) {
                // Reckless to a place: the same order, with the route switched on inside. Again when the game makes it anew.
                CHECK(world().extra(car).isAuto && last(Fact::DriveAuto, 6) == 0x199003 && world().fleeStyle(0) == 0x199003);
                CHECK(world().fleeStyle(1) == 0x44389204 && world().fleeStyle(2) == 0x44389204 && near_(world().fleeSpeed(2), 400 / 3.6f));
                world().flee(0x199003, 256), move(5, 20);
                CHECK(world().fleeStyle(2) == 0x44389204 && near_(world().fleeSpeed(2), 400 / 3.6f));
                // It goes somewhere else: the driver takes over.
                const V here = world().place(car);
                world().setPlace(car, {here.x, here.y - 1200, here.z}), move(10, 20);
                CHECK(!world().extra(car).isAuto && last(Fact::DriveAround, 5) == 0x44389204 && last(Fact::DriveAround, 6) == 1);
                world().setPlace(car, here);
            } else {
                if (isSeen) move(500, 20);
                CHECK(last(Fact::DriveAround, 5) == 0x44389204 && last(Fact::DriveAround, 6) == 1 && number(Fact::DriveAround, 4) == 62);
            }
            const int orders = world().calls[Fact::DriveAuto];
            r.set("How it drives", -1), r.frames(2);
            CHECK(last(Fact::DriveAuto, 2) == 2 && number(Fact::DriveAuto, 5) == 35 && last(Fact::DriveAuto, 6) == 0x4199003);
            move(700, 20);
            CHECK(world().extra(car).isAuto == works && (world().calls[Fact::DriveTo] > 0) == !works);
            if (works) {
                CHECK(world().calls[Fact::DriveAuto] == orders + 1);
                // The usual driver along the route: we brake behind somebody slow, not for somebody beside.
                r.to({"Driving tuner", "Start from"}), r.to({"The usual driver"}), r.back(), r.back(), move(60, 30);
                CHECK(!world().extra(car).isAuto && last(Fact::DriveAround, 5) == 0x44389204);
                const V me = world().place(car);
                const Handle beside = r.traffic(me.x + 5, me.y + 45);
                const int slowed = world().calls[Fact::DriveSpeed];
                move(20, 30);
                CHECK(world().calls[Fact::DriveSpeed] == slowed);
                world().setPlace(beside, {me.x, world().place(car).y + 28, me.z}), move(20, 30);
                CHECK(world().calls[Fact::DriveSpeed] > slowed && number(Fact::DriveSpeed, 2) < 25 && number(Fact::DriveSpeed, 2) > 0);
                world().setPlace(beside, {me.x + 300, me.y, me.z}), move(400, 30);
                CHECK(near_(number(Fact::DriveSpeed, 2), 220 / 3.6f));
            }
            const V now = world().place(car);
            world().setPlace(car, {to[0], to[1] - 5, now.z}), r.frames(10);
            CHECK(r.shows("you are there") && !world().extra(car).isAuto);
            // Past it, beside the road: that is as near as it gets. And slower before.
            if (works && isSeen) {
                r.set("How it drives", -1), world().setPlace(car, {to[0] + 25, to[1] - 100, now.z}), r.to({"Drive me to the waypoint"}), move(150, 20);
                CHECK(world().fleeSpeed(2) < 40);
                move(200, 20);
                CHECK(r.shows("you are there") && !world().extra(car).isAuto);
            }
            // Getting out ends it as well.
            world().setPlace(car, now), r.to({"Drive me to the waypoint"}), r.frames(2);
            world().sit(world().player, {}), world().extra(car).driver = {}, r.frames(20);
            CHECK(!world().extra(car).isAuto && world().calls[Fact::SetVelocity] == pushes); // the game drives, and nobody helps
        });
        CHECK(works || r.console.logHas("does not go by itself")); // where it works it is said too when the car is held up for long
    }
}

// The player's own way of driving: every number gets to the game, while it drives, and stays on the disk.
void drivingTuner() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(10);
        const auto last = [](Fact f, int i) { return static_cast<int>(world().last[f][static_cast<size_t>(i)]); };
        const auto number = [](Fact f, int i) { return std::bit_cast<float>(static_cast<uint32_t>(world().last[f][static_cast<size_t>(i)])); };
        const auto near_ = [](float a, float b) { return std::abs(a - b) < 0.01f; };
        const auto move = [&](int frames, float speed) { for (int i = 0; i < frames; i++) world().extra(car).velocity = {0, speed, 0}, r.frames(1); };
        r.open(), r.to({"My vehicle", "Autopilot"}), r.set("How it drives", 1), r.to({"Just drive"}), move(30, 20);
        // Reckless races, and brakes later. Calm takes the car as it is, and does not race.
        CHECK(near_(number(Fact::DriveCare, 2), 1.3f) && near_(number(Fact::DriveCare, 4), 1) && near_(number(Fact::DriveRace, 2), 1) && near_(number(Fact::DrivePush, 2), 1));
        r.set("How it drives", -1), move(60, 20);
        CHECK(near_(number(Fact::DriveCare, 2), 1) && near_(number(Fact::DriveCare, 4), 1) && near_(number(Fact::DriveRace, 2), 0) && near_(number(Fact::DrivePush, 2), 0));
        r.set("How it drives", 1), move(60, 20);
        r.to({"Driving tuner", "Start from"}), r.to({"The usual driver"}), r.back(), move(60, 20);
        const int before = world().calls[Fact::DriveAround];
        // A few steps in a row are one new order, and from then on it is Mine that drives.
        r.set("Speed in bends", 4), r.set("Trust in the brakes", -2), move(60, 20);
        CHECK(near_(number(Fact::DriveCare, 2), 0.9f) && near_(number(Fact::DriveCare, 4), 1.2f) && last(Fact::DriveAround, 5) == 0x40389204);
        CHECK(world().calls[Fact::DriveAround] > before && world().calls[Fact::DriveAround] <= before + 3);
        r.set("Highest speed", 3), r.set("Pushy", -5), move(60, 20);
        CHECK(near_(number(Fact::DriveAround, 4), 250 / 3.6f) && near_(number(Fact::DrivePush, 2), 0.5f));
        r.to({"Road habits"}), r.to({"Around things"}), r.to({"Against the traffic"}), move(60, 20);
        CHECK(last(Fact::DriveAround, 5) == ((0x40389204 | 0x20) & ~0x200));
        r.back();
        // Without our brake, nobody in front changes the speed.
        const V me = world().place(car);
        const Handle slow = r.traffic(me.x, me.y + 30);
        r.set("Brakes for traffic", -1), move(60, 20);
        const int slowed = world().calls[Fact::DriveSpeed];
        world().setPlace(slow, {me.x, world().place(car).y + 28, me.z}), move(20, 30);
        CHECK(world().calls[Fact::DriveSpeed] == slowed);
        world().setPlace(slow, {me.x + 300, me.y, me.z});
        // Kept, then something else, then back.
        r.to({"Start from", "My driving 1"}), r.to({"Reckless"}), move(60, 20);
        CHECK(last(Fact::DriveAuto, 2) == 4 && last(Fact::DriveAuto, 6) == 0x199003 && world().extra(car).isAuto);
        CHECK(near_(number(Fact::DriveCare, 2), 1.3f) && near_(number(Fact::DriveCare, 4), 1) && near_(number(Fact::DriveRace, 2), 1));
        r.back(), r.to({"Road habits", "Around things"});
        CHECK(r.shows("own habits"));
        r.back(), r.to({"Start from", "My driving 1"}), move(60, 20);
        CHECK(!world().extra(car).isAuto && last(Fact::DriveAround, 5) == ((0x40389204 | 0x20) & ~0x200) && near_(number(Fact::DriveCare, 4), 1.2f));
        // Two hits, and what the page says about it.
        move(100, 30), move(100, 5), move(100, 30), move(100, 5);
        r.back();
        CHECK(r.find("This trip") && r.shows(" 2 hits, 0 stuck"));
        // Off again: the car is as it was.
        r.back(), r.to({"Stop"});
        CHECK(near_(number(Fact::DriveCare, 2), 1) && near_(number(Fact::DriveCare, 4), 1));
    });
    const chancla::Saved s = r.kept();
    CHECK(s.tuning.value[1] == 250 && s.tuning.value[6] == 120 && s.keptTuning[0].isUsed == 1 && s.keptTuning[0].value[6] == 120 && s.keptTuning[1].isUsed == 0);
    CHECK(r.console.logHas("this trip: ") && r.console.logHas(" 2 hits, 0 stuck"));
}

// A blow shakes the camera for a moment. Focus is filled and held while the menu comes in, however it goes: at once or bit by bit.
void shakesAndFocus() {
    for (const bool isGone : {false, true}) {
        Run r;
        if (isGone) world().focus[0] = 0;
        world().isShaking = true; // left by a build before
        r.play([&] {
            CHECK(!world().isShaking && world().focus[0] == 80 && world().focus[1] == 80);
            for (int i = 0; i < 60; i++) world().focus[0] *= 0.97f, r.frames(1);
            CHECK(world().focus[0] == 80);
            world().focus[0] = 0, r.frames(3);
            CHECK(world().focus[0] == 80);
            r.open(), r.to({"Me", "Superpowers", "Shout"}), r.frames(40);
            CHECK(world().calls[Fact::CamShake] == 1);
            CHECK(!world().isShaking);
            r.go({"Camera"}), r.set("Camera shake", 2), r.frames(40);
            CHECK(world().isShaking);
            r.set("Camera shake", -2), r.frames(10);
            CHECK(!world().isShaking);
            r.frames(1400), world().focus[0] = 7, r.frames(3000);
            CHECK(world().focus[0] == 7); // later on it is the game's own
        });
        CHECK(r.console.logHas(isGone ? "focus 0.0 and 80.0" : "focus 60.0 and 80.0") && r.console.logHas("less than before. During: the game or loading") && r.console.logHas("focus 7.0 and 80.0"));
    }
}

// The bar stays full, in the game's own way and by filling it. The ability without a bar belongs to the game, and off is off.
void endlessFocus() {
    Run r;
    world().focus[1] = world().focusMost[1] = 0, world().isFocusEndless[1] = true;
    const auto use = [&](float left) { world().focus[0] = left, r.frames(60); };
    r.play([&] {
        r.frames(2500); // what is held after loading has let go
        use(20), CHECK(world().focus[0] == 20 && !world().isFocusEndless[0]);
        r.open(), r.to({"Me", "Unlimited focus"}), r.frames(60);
        CHECK(world().focus[0] == 80 && world().isFocusEndless[0] && world().isFocusEndless[1]);
        use(0), CHECK(world().focus[0] == 80);
        r.press(cross), r.frames(60);
        CHECK(!world().isFocusEndless[0] && world().isFocusEndless[1]);
        use(30), CHECK(world().focus[0] == 30);
        r.press(cross), r.frames(60);
        CHECK(world().focus[0] == 80 && world().isFocusEndless[0]);
    });
    CHECK(!world().isFocusEndless[0] && world().isFocusEndless[1]); // the menu has gone
    CHECK(r.console.logHas("endless focus: 0, had 20.0 of 80.0") && r.console.logHas("endless focus: 0, fell to 0.0 of 80.0") && !r.console.logHas("endless focus: 1"));
}

// The record that the phone shows: levels with all that comes with them, weight, meals, and what the gym is for.
void training() {
    Run r;
    r.play([&] {
        World& w = world();
        auto &jason = w.fit.one[0], &lucia = w.fit.one[1];
        constexpr int jasonId = 71, luciaId = 72;
        const auto rank = [&](int id, int which) { return w.ranks[{id, which}]; };
        r.open(), r.to({"Me", "Training"}), r.frames(60);
        r.find("Strength"), CHECK(r.shows("1 of 4"));
        r.press(right), r.press(right), r.frames(3);
        CHECK(r.shows("3 of 4") && jason.number(0x14) == 2 && jason.number(0x18) == 0 && jason.number(0x1c) == 0 && jason.number(4) == 9);
        CHECK(rank(jasonId, 29) == 80 && w.bodyRanks[29] == 80 && rank(jasonId, 30) == 120 && rank(jasonId, 0) == 110 && w.bodyRanks[30] == 120 && w.bodyRanks[0] == 110);
        CHECK(w.last[Fact::FitnessTold][0] == 0x25350e5c && w.last[Fact::FitnessTold][1] == 0xba36579a && w.last[Fact::FitnessTold][2] == 2);
        r.press(left), r.frames(3);
        CHECK(jason.number(0x14) == 1 && rank(jasonId, 30) == 110 && rank(jasonId, 0) == 100 && lucia.number(0x14) == 0);
        r.set("Who", 2);
        r.to({"Everything to the top"}), r.frames(5);
        CHECK(lucia.number(0x14) == 4 && lucia.number(0x20) == 3 && lucia.number(0x2c) == 3 && lucia.number(4) == 16 && rank(luciaId, 29) == 100 && rank(luciaId, 30) == 130 && rank(luciaId, 31) == 130);
        CHECK(w.bodyRanks[29] == 60 && w.bodyRanks[30] == 110 && r.shows("fully trained")); // somebody else stands there
        r.set("Who", -2);
        r.set("Weight", 2), CHECK(jason.number(8) == 3 && jason.number(4) == 7 && rank(jasonId, 14) == 100 && r.shows("Very heavy"));
        r.set("Most health", 3), CHECK(rank(jasonId, 30) == 140 && rank(jasonId, 0) == 130 && r.shows("140"));
        // Time goes on: without us it gets worse, with us it does not.
        CHECK(*jason.time(1) == 1000500 && *jason.time(9) == 900000);
        r.to({"Training never fades"}), r.to({"Never hungry"}), r.frames(100);
        CHECK(*jason.time(1) == 1000000 + 96 * 3600 && jason.time(0) == nullptr && *jason.time(9) == 1000000 && jason.object[0x81] == 0);
        CHECK(*lucia.time(0) == 1000000 + 48 * 3600 && *lucia.time(9) == 1000000);
        *reinterpret_cast<uint32_t*>(jason.object + 0x60) = 1100000, r.frames(100);
        CHECK(*jason.time(1) == 1100000 + 96 * 3600 && *jason.time(9) == 1100000);
        r.to({"Training never fades"}), r.to({"Never hungry"}), r.frames(5);
        *reinterpret_cast<uint32_t*>(jason.object + 0x60) = 1200000, r.frames(100);
        CHECK(*jason.time(1) == 1100000 + 96 * 3600 && *jason.time(9) == 1100000);
        // The new body: once, in place, and not in a mission.
        *reinterpret_cast<uint32_t*>(jason.object + 0x58) = 1, r.to({"Show my new body"}), r.frames(5);
        CHECK(w.switched == 0 && r.shows("finish the mission first"));
        *reinterpret_cast<uint32_t*>(jason.object + 0x58) = 0, r.press(cross), r.press(cross), r.frames(5);
        CHECK(w.switched == 1 && jason.time(6) != nullptr);
        *reinterpret_cast<uint32_t*>(jason.list + 0x10) -= 1, r.frames(120); // the game has seen to it
        CHECK(w.switching == 0);
        // Her fifth strength is the body of the steroids, whatever she weighs. One less, and she has her own weight again.
        r.find("Strength"), CHECK(r.shows("2 of 4"));
        const uint32_t jasonNow = w.character;
        w.character = 0xd058819f, r.frames(5), CHECK(r.shows("5, steroids"));
        r.press(right), r.frames(3), CHECK(lucia.number(0x14) == 4);
        r.press(left), r.frames(3);
        CHECK(r.shows("4 of 5") && lucia.number(0x14) == 3 && lucia.number(4) == 13 && w.bodyRanks[29] == 90 && w.bodyRanks[14] == 60 && rank(luciaId, 30) == 130);
        r.press(right), r.frames(3);
        CHECK(r.shows("5, steroids") && lucia.number(4) == 16 && w.bodyRanks[29] == 100 && w.bodyRanks[14] == 40 && rank(luciaId, 30) == 130);
        r.to({"Show my new body"}), r.frames(5), CHECK(w.switched == 2 && lucia.time(6) != nullptr);
        *reinterpret_cast<uint32_t*>(lucia.list + 0x10) -= 1, r.frames(120);
        w.character = jasonNow;
        // As somebody else there is nobody to train. And another save has the two in other places.
        const uint32_t him = w.character;
        w.character = 0x1234, r.find("Cardio"), r.press(right), r.frames(3);
        CHECK(r.shows("only as Jason or Lucia") && jason.number(0x20) == 0);
        w.character = him;
        std::memset(jason.object, 0, sizeof jason.object), r.frames(5), r.press(right), r.frames(3);
        CHECK(jason.number(0x20) == 0);
        w.makeFit(), r.frames(300), r.press(right), r.frames(3);
        CHECK(jason.number(0x20) == 1);
    });
    // Focus: ten more of its most with each level, and the bar is looked at. What a test build took away comes back.
    Run b;
    b.play([&] {
        World& w = world();
        w.focusMost[0] = w.focus[0] = 80, w.ranks[{71, 3}] = w.bodyRanks[3] = 20;
        const auto rank = [&](int number) { return w.ranks[{71, number}]; };
        b.open(), b.to({"Me", "Training"}), b.frames(60), CHECK(rank(3) == 100 && w.bodyRanks[3] == 100);
        b.find("Focus"), b.press(right), b.frames(90);
        CHECK(std::abs(w.focusMost[0] - 88) < 0.1f && b.shows("80.0 &gt; 88.0") && w.fit.one[0].number(0x2c) == 1);
        CHECK(w.bodyRanks[33] == 110 && rank(33) == 110 && w.bodyRanks[3] == 110 && rank(3) == 110 && w.bodyRanks[27] == 100 && rank(27) == 100 && rank(28) == 100);
        b.press(right), b.press(right), b.frames(90), CHECK(rank(33) == 130 && b.shows("88.0 &gt; 104.0"));
        b.press(left), b.frames(90), CHECK(w.bodyRanks[33] == 120 && rank(3) == 120);
        b.set("Most focus", 2), CHECK(w.bodyRanks[33] == 140 && b.shows("140")), b.frames(90), CHECK(b.shows("96.0 &gt; 112.0"));
        w.ranks[{71, 33}] = w.bodyRanks[33] = 0, b.press(right), CHECK(rank(33) == 10 && rank(3) == 10);
    });
    CHECK(b.console.logHas("training: most focus and the bar 80.0 > 88.0") && b.console.logHas("training: focus was filled up to"));
    for (const char* line : {"training: found Jason", "training: found Lucia"}) CHECK(b.console.logHas(line)); // the log of the long run begins later
    for (const char* line : {"training: Jason, Strength from 1 to 2", "training: the new body is there"}) CHECK(r.console.logHas(line));
}

// Nitro that never ends, also where there was none. Nobody falls off. And how fast it goes.
void nitroBikeAndSpeed() {
    for (const bool fits : {true, false}) {
        Run r;
        r.play([&] {
            World& w = world();
            w.nitroFits = fits;
            const Handle car = r.drive();
            r.open(), r.to({"My vehicle", "Unlimited nitro"}), r.frames(150);
            CHECK(w.nitroLevel[car] == 1 && w.extra(car).parts.contains(0x587b20f4) && w.nitroRoom[car] == (fits ? 0 : 100));
            w.nitroLevel[car] = 0.2f, r.frames(30), CHECK(w.nitroLevel[car] == 1);
            r.press(cross), r.frames(30), w.nitroLevel[car] = 0.2f, r.frames(40);
            CHECK(w.nitroLevel[car] == 0.2f && w.nitroRoom[car] == 0);
            r.to({"Never falls off a bike"}), r.frames(40);
            CHECK(w.last[Fact::StaySeated][2] == 1);
            r.back(1), r.to({"Me", "God mode"}), r.frames(40), r.press(cross), r.frames(60);
            CHECK(w.last[Fact::StaySeated][2] == 1); // God mode takes only its own away
            r.back(1), r.to({"My vehicle", "Never falls off a bike"}), r.frames(10);
            CHECK(w.last[Fact::StaySeated][2] == 0);
            // The number is the vehicle's own speed, which falls while it rolls.
            const auto reads = [&](float times, const char* unit, const char* other) {
                const float speed = w.extra(car).velocity.y * times;
                bool isNear = false;
                for (int i = -3; i <= 3; i++) isNear |= r.shows(std::to_string(static_cast<int>(speed) + i));
                return speed > 20 && isNear && r.shows(unit) && !r.shows(other);
            };
            r.to({"Speedometer"}), r.back(3), w.extra(car).velocity = {0, 42, 0}, r.frames(60), CHECK(reads(3.6f, "km/h", "mph"));
            std::ofstream("build/pictures/speedometer.svg") << w.svg("<rect width='1920' height='1080' fill='#556'/>");
            w.isMetric = false, r.frames(60), CHECK(reads(2.23694f, "mph", "km/h")); // changed in the game while driving
            w.isMetric = true, r.frames(60), CHECK(reads(3.6f, "km/h", "mph"));
            w.sit(w.player, {}), r.frames(60), CHECK(r.shownNothing());
        });
    }
}

// The time from shot to shot in the table of the gun, which is the game's own again when it is over. And a new pull after each shot.
void rapidFire() {
    Run r;
    const auto is = [](float usual, float other) { return std::abs(world().waits[0].seconds - usual) < 0.0005f && std::abs(world().waits[1].seconds - other) < 0.0005f; };
    const bool isKnown = world().version.rows[static_cast<int>(Fact::HeldThings)].address != 0;
    r.play([&] {
        World& w = world();
        w.waits[0].seconds = 0.1f, w.waits[1].seconds = 0.06f, w.waits[2].seconds = 77; // the last is no time
        r.open(), r.to({"Weapons", "Aim"}), r.set("Rapid fire", 1), r.frames(30);
        CHECK(is(0.1f, 0.06f)); // nothing in the hand
        if (!isKnown) return;
        w.heldGun = w.make(4, 0x77, {0, 0, World::ground}, 0), r.frames(30);
        CHECK(is(0.05f, 0.03f) && w.waits[2].seconds == 77 && r.shows("100 &gt; 50 ms"));
        r.set("Rapid fire", 2), r.frames(30), CHECK(is(0.02f, 0.012f));
        w.waits[0].seconds = 0.2f, r.frames(30), CHECK(is(0.04f, 0.012f)); // the game wrote it anew
        r.set("Rapid fire", -3), r.frames(30), CHECK(is(0.2f, 0.06f));
        w.waits[0].seconds = 0.1f, r.set("Rapid fire", 3), r.frames(30), CHECK(is(0.02f, 0.012f));
        // A pull for each shot, as long as R2 is held, and none before the first.
        r.back(3), r.frames(20);
        int pulls = 0;
        bool was = false;
        const auto hold = [&](int frames, bool shoots) {
            pulls = 0;
            for (int i = 0; i < frames; i++) {
                w.buttons = r2;
                r.frames(1);
                const bool sees = w.seenByGame & r2;
                r.me().flags[-2] = shoots && sees && !was;
                pulls += sees && !was, was = sees;
            }
        };
        hold(60, false), CHECK(pulls == 1);
        w.buttons = 0, r.frames(10), was = false;
        hold(120, true), CHECK(pulls >= 10);
        for (int i = 0; i < 60; i++) w.buttons = r2, r.me().flags[-2] = true, r.frames(1), CHECK(i < 5 || (w.seenByGame & r2)); // this one goes on by itself
        w.buttons = 0, r.me().flags[-2] = false, r.frames(10);
        w.buttons = r2, r.frames(3), CHECK(w.seenByGame & r2), w.buttons = 0, r.frames(5);
        w.hasWait = false, r.open(), r.to({"Weapons", "Aim"}), r.set("Rapid fire", -1), r.frames(30);
        CHECK(r.shows("not with this weapon") && is(0.1f, 0.06f));
        w.hasWait = true, r.frames(30), CHECK(is(0.1f / 3, 0.02f));
    });
    CHECK(is(0.1f, 0.06f));
    if (isKnown) CHECK(r.console.logHas("rapid fire: from shot to shot 100 > 50 ms"));
}

// The middle of the first figure on the screen, from the left, of 3840.
double middleOfFigure() {
    const std::string all = world().svg("");
    const size_t from = all.find("<path d='M");
    double x, y, wide;
    return from != std::string::npos && sscanf(all.c_str() + from, "<path d='M%lf %lfh%lf", &x, &y, &wide) == 3 ? x + wide / 2 : -1;
}
// Who stands ahead gets a frame, who stands behind gets none. And the whole map.
void throughWalls() {
    Run r;
    r.play([&] {
        World& w = world();
        const V at = w.place(w.player);
        w.turnCamera({0, 1, 0, 0});
        for (const Handle h : w.all(3)) if (!(h == w.player)) w.setPlace(h, {at.x, at.y - 60, at.z});
        r.open(), r.to({"Weapons", "Aim", "People through walls"}), r.back(3), r.frames(60);
        CHECK(r.shownNothing());
        const Handle a = w.make(3, 0x1234567890ull, {at.x + 2, at.y + 20, at.z}, 0), b = w.make(3, 0x1234567890ull, {at.x - 30, at.y + 90, at.z}, 0);
        r.frames(5), CHECK(w.shownFigures() == 4);
        std::ofstream("build/pictures/through-walls.svg") << w.svg("<rect width='1920' height='1080' fill='#556'/>");
        // While the camera turns, the frame is where the person is seen in this very picture.
        w.setPlace(b, {at.x, at.y - 60, at.z});
        const auto turnTo = [&](float angle) { w.turnCamera({std::sin(angle), std::cos(angle), 0, 0}); };
        float angle = -0.1f;
        for (int i = 0; i < 20; i++) turnTo(angle += 0.01f), r.frames(1);
        const float side = 2 * std::cos(angle) - 20 * std::sin(angle), along = 2 * std::sin(angle) + 20 * std::cos(angle);
        CHECK(std::abs(middleOfFigure() - (0.5f + 0.5f * side / along) * 3840) < 6);
        turnTo(0), r.frames(10), CHECK(std::abs(middleOfFigure() - (0.5f + 0.5f * 2 / 20) * 3840) < 6); // still again
        r.frames(20), w.setPlace(b, {at.x - 30, at.y + 90, at.z});
        w.extra(a).isDead = true, r.frames(5), CHECK(w.shownFigures() <= 4);
        w.setPlace(b, {at.x, at.y + 400, at.z}), w.setPlace(a, {at.x, at.y - 9, at.z}), r.frames(5), CHECK(r.shownNothing());
        r.open(), r.to({"Weapons", "Aim", "People through walls"}), r.back(2), r.to({"World and time", "Reveal the whole map"});
        for (int i = 0; i < 100 && !w.redrawn; i++) r.frames(60);
        if (!CHECK(w.uncovered == 573 * 733 && w.redrawn == 1)) printf("    %d places, drawn %d\n", w.uncovered, w.redrawn);
    });
    CHECK(r.console.logHas("map: all of it was shown"));
}

// The player sits beside the other one, with the police behind them: what the vehicle was told goes into the log.
void howTheyDrive() {
    alignas(16) static uint8_t mind[0x100], tree[0x100], order[0x400], road[0x400];
    const auto put = [](uint8_t* to, size_t place, auto v) { std::memcpy(to + place, &v, sizeof v); };
    for (uint8_t* p : {order, road}) std::memset(p, 0, 0x400);
    put(mind, 0x78, tree), put(tree, 0x10, 2u), put(tree, 0x30, order);
    put(order, 0xd0, 0x1401e2u), put(order, 0x68, 1), put(order, 0x20, road), put(order, 0x248, 4), put(order, 0x140, 0x109035), put(order, 0x1d4, 55.0f);
    put(road, 0xd0, 0x1ceu), put(road, 0x1d4, 55.0f), put(road, 0x100, 0xc0ffee);
    const bool isKnown = world().version.rows[static_cast<uint32_t>(Fact::CarMind)].address != 0;
    for (const bool isLong : {true, false}) { // the pretended log holds only the last lines, so it is read after the short one
        Run r;
        put(order, 0x140, 0x109035);
        r.play([&] {
            world().mind = mind;
            const Handle car = r.drive(20), other = world().make(3, 0x3333333333333333, {100, 200, World::ground + 1}, 0, 7);
            const auto move = [&](int frames) { for (int i = 0; i < frames; i++) world().extra(car).velocity = {0, 20, 0}, r.frames(1); };
            world().stars = 3, move(80);
            CHECK(!r.shows("watching how they drive")); // the player drives
            world().extra(car).driver = other, world().extra(other).car = car, move(40);
            CHECK(r.shows("watching how they drive") == isKnown);
            r.traffic(world().place(car).x, world().place(car).y + 14), move(20);
            put(order, 0x140, 0x109034), move(isLong ? 1300 : 60);
            world().stars = 0, move(40);
            CHECK(r.shows("it is in the log") == (isKnown && isLong));
        });
        if (isLong) continue;
        for (const char* line : {"they drive: order 0 kind 1E2 mode 4 style 109035 most 55.0", "they drive: order 1 kind 1CE", "style 109034", "they drive: in 1CE at 100: 00C0FFEE", "they drive: in 1E2 at 260:", "they drive: stars 3 speed ", " turned 0.0 ahead ", " its speed 0.0"})
            CHECK(r.console.logHas(line) == isKnown);
    }
}

void aimLock() {
    for (const bool upIsDown : {false, true}) {
        Run r;
        r.play([&] {
            world().setPlace(world().player, {100, 200, World::ground + 1});
            r.me().inHand = 0x362c337e;
            const Handle poor = world().make(3, 0x3333333333333333, {102.5f, 216, World::ground + 1}, 0, 3);
            r.open(), r.to({"Weapons", "Aim"}), r.set("Aimbot", 1);
            // A camera that turns with the stick the game sees, and does not feel the first bit of it.
            float yaw = 0, pitch = -0.02f, worst = 0;
            const auto look = [&](int frames, bool isRunning, bool isLooked) {
                for (int i = 0; i < frames; i++) {
                    if (isRunning) { V p = world().place(poor); p.x += 5 * 0.016f, world().setPlace(poor, p); }
                    lookTo(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
                    world().buttons = l2, r.frames(1);
                    const auto felt = [](uint8_t v) { const float f = (v - 127.5f) / 127.5f; return std::abs(f) < 0.15f ? 0 : f; };
                    yaw -= felt(world().seenStick[2]) * 3.5f * 0.016f, pitch -= felt(world().seenStick[3]) * (upIsDown ? -2.0f : 2.0f) * 0.016f;
                    const V p = world().place(poor), eye = {100, 196, World::ground + 3};
                    const float dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z + 0.62f - eye.z;
                    if (isLooked) worst = std::max({worst, std::abs(std::atan2(-dx, dy) - yaw), std::abs(std::atan2(dz, std::hypot(dx, dy)) - pitch)});
                }
            };
            look(90, false, false), look(60, false, true);
            printf("      aim: %.3f rad off standing", worst);
            CHECK(worst < 0.02f);
            worst = 0, look(40, true, false), look(80, true, true);
            printf(", %.3f running\n", worst);
            CHECK(worst < 0.05f);
            world().buttons = 0, r.frames(3);
            CHECK(world().seenStick[2] == 128 && world().seenStick[3] == 128);
            r.set("Aimbot", -1), world().buttons = l2, r.frames(3), world().buttons = 0;
            CHECK(world().seenStick[2] == 128);
        });
        CHECK(r.console.logHas("aim: the head is found"));
    }
}

// Who the aim help picks, and that it stays with them.
void aimPicks() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        r.me().inHand = 0x362c337e;
        const auto somebody = [](float x, float y) { return world().make(3, 0x3333333333333333, {x, y, World::ground + 1}, 0, 3); };
        // The camera is at 100, 196 and looks ahead. Beside the middle: one close by, one far away with the smaller angle, a bird right in it.
        const Handle close = somebody(101.0f, 206), far = somebody(103, 270), bird = somebody(100, 214);
        *reinterpret_cast<uint32_t*>(*reinterpret_cast<uint8_t**>(world().memory(bird) + 0x20) + 0x264) = 0x11111111;
        r.open(), r.to({"Weapons", "Aim"}), r.set("Aimbot", 1);
        const auto look = [&](float x, float y) { const float l = std::hypot(x, y); lookTo(x / l, y / l, -0.12f); };
        // Which way the stick is pushed tells whom it wants.
        const auto pushed = [&] { return world().seenStick[2] - 128; };
        look(0, 1), world().buttons = l2, r.frames(20);
        CHECK(pushed() > 10); // the close one, to the right
        look(1.0f, 10), r.frames(5);
        CHECK(std::abs(pushed()) < 8); // on them
        // They die: it stays where it is, and goes to nobody else.
        world().extra(close).isDead = true, r.frames(2);
        for (int i = 0; i < 60; i++) { r.frames(1); if (!CHECK(pushed() == 0)) break; }
        // L2 again: the next one.
        world().buttons = 0, r.frames(5), look(1.5f, 74), world().buttons = l2, r.frames(20);
        CHECK(pushed() > 5);
        // Out of sight it waits, and does not take another.
        const Handle other = somebody(100.5f, 215);
        (void)far, (void)other;
        r.frames(60);
        CHECK(pushed() > 5);
        world().buttons = 0, r.frames(3);
    });
}

void amounts() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        for (int i = 0; i < 30; i++) world().make(3, 0x3333333333333333, {80 + 2 * static_cast<float>(i), 225, World::ground + 1}, 0, 3), r.traffic(60 + 5 * static_cast<float>(i), 240);
        const int people = world().count(3);
        r.open(), r.to({"World and time", "Streets"});
        r.set("People", -2), r.frames(300);
        const int half = people - world().count(3);
        CHECK(half > 7 && half < 23 && world().count(2) == 30);
        r.set("Traffic", -4), r.frames(400);
        CHECK(world().count(2) == 0);
        r.set("People", -2), r.frames(300);
        CHECK(people - world().count(3) == 30);
        r.set("Traffic", 8), r.frames(100);
        const float range = std::bit_cast<float>(static_cast<uint32_t>(world().last[Fact::CarsRange][0]));
        CHECK(range == 2 && world().calls[Fact::CarsFill] == 1 && world().calls[Fact::PeopleFill] == 0);
        CHECK(r.shows("0 cars"));
    });
}

void rewindTwice() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(15);
        r.open(), r.to({"World and time", "Rewind", "Remember"});
        for (int round = 0; round < 3; round++) {
            for (int i = 0; i < 500; i++) world().extra(car).velocity = {0, 15, 0}, r.frames(1);
            const float far = world().place(car).y;
            r.find("Rewind now"), r.press(cross), r.frames(400);
            CHECK(!r.shows("s left") && world().place(car).y < far - 60);
        }
        // Switched off it stays off, whatever the thumb does.
        r.find("Remember"), r.press(cross), r.back(4);
        for (int i = 0; i < 2; i++) world().buttons = left, r.frames(4), world().buttons = 0, r.frames(4);
        world().sit(world().player, {}), r.frames(60);
        r.open(), r.to({"World and time", "Rewind"});
        CHECK(r.shows("Start remembering"));
    });
}

void realZombies() {
    Run r;
    r.play([&] {
        world().mayAttackMe = true;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        std::vector<Handle> close, far;
        for (int i = 0; i < 4; i++) close.push_back(world().make(3, 0x3333333333333333, {95 + 3 * static_cast<float>(i), 210, World::ground + 1}, 0, 3));
        const auto isUndead = [](Handle h) { return world().extra(h).brawl == 0x2222; }; // one of the real ones
        const auto real = [&] {
            int n = 0;
            for (const Handle h : world().all(3)) if (isUndead(h) && std::ranges::find(close, h) == close.end()) n++;
            return n;
        };
        const int before = world().count(3);
        r.open(), r.to({"Chaos", "Zombies"}), r.frames(1500);
        CHECK(real() >= 8 && real() <= 20 && r.shows("ZOMBIES"));
        for (const Handle h : close) CHECK(!isUndead(h) && world().extra(h).isDrunk); // they stay who they are
        // Where the moves are known nobody has the game's order to fight, which makes them back off.
        CHECK((world().calls[Fact::Attack] == 0) == (world().version.rows[static_cast<int>(Fact::ClipSet)].address != 0));
        for (const Handle h : world().all(3)) if (isUndead(h) && std::ranges::find(close, h) == close.end()) CHECK(!world().extra(h).isDrunk);
        CHECK(r.me().health < 80);
        // Somebody who comes along further away is one of them soon.
        r.me().health = 80;
        for (const Handle h : world().all(3)) if (real() > 12 && isUndead(h) && std::ranges::find(close, h) == close.end()) world().extra(h).isDead = true;
        r.frames(2500);
        CHECK(real() >= 8 && real() <= 20);
        r.to({"Zombies"}), r.frames(200);
        CHECK(world().count(3) == before && real() == 0);
        for (const Handle h : close) CHECK(!world().extra(h).isDrunk && !world().extra(h).isCalm);
    });
    CHECK(r.console.logHas("the real ones are here"));
}

void fightsOurWay() {
    Run r;
    r.play([&] {
        world().mayAttackMe = true, world().combatWorks = false;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        std::vector<Handle> people;
        for (int i = 0; i < 6; i++) people.push_back(world().make(3, 0x3333333333333333, {90 + 3 * static_cast<float>(i), 212, World::ground + 1}, 0, 3));
        const Handle car = r.traffic(112, 215), driver = people[0];
        world().sit(driver, car);
        r.open(), r.to({"Chaos", "Zombies"}), r.frames(60);
        CHECK(!world().extra(driver).car.low); // out, and it stays that way
        r.frames(900);
        CHECK(!world().extra(driver).car.low && r.me().health < 80 && world().calls[Fact::Hurt] >= 3);
        r.to({"Zombies"}), r.frames(60);
        const int hits = world().calls[Fact::Hurt];
        r.to({"Riot"}), r.frames(900);
        CHECK(world().calls[Fact::Hurt] > hits || world().calls[Fact::Bullet] > 3);
        r.to({"Riot"}), r.frames(60);
        for (const Handle h : people) CHECK(!world().extra(h).isCalm);
    });
    CHECK(r.console.logHas("zombies: struck"));
}

// A zombie walks up, strikes with the moves the game has for it, and goes on. With God mode it only looks like it hurts.
void strikes() {
    for (const bool areThere : {true, false}) {
        Run r;
        const bool hasMoves = areThere && world().version.rows[static_cast<int>(Fact::ClipSet)].address != 0;
        r.play([&] {
            world().mayAttackMe = true, world().hasNoStrikes = !hasMoves, world().noModel = {0xfbc06c02c6060292, 0x45ab7e764ce674a0, 0xcf33e8150110e5c8};
            world().setPlace(world().player, {100, 200, World::ground + 1});
            for (int i = 0; i < 4; i++) world().make(3, 0x3333333333333333, {97 + 2 * static_cast<float>(i), 208, World::ground + 1}, 0, 3);
            r.open(), r.to({"Chaos", "Zombies"});
            for (int i = 0; i < 600 && r.me().health == 80; i++) r.frames(2);
            CHECK(r.me().health < 80 && (world().calls[Fact::ClipPlay] > 0) == hasMoves && (world().calls[Fact::Attack] > 0) == !hasMoves);
            const int hurts = world().calls[Fact::Hurt];
            r.me().health = 100000, r.frames(1500);
            CHECK(world().calls[Fact::Hurt] > hurts); // again and again
            r.back(), r.to({"Me", "God mode"}), r.frames(100);
            const int played = world().calls[hasMoves ? Fact::ClipPlay : Fact::Attack];
            r.frames(1000);
            CHECK(world().calls[hasMoves ? Fact::ClipPlay : Fact::Attack] > played && r.me().health > 0);
            r.back(1), r.to({"Chaos", "Zombies"}), r.frames(200);
        });
        CHECK(r.console.logHas(hasMoves ? "zombies: ways to strike 3" : "zombies: ways to strike 0") || !hasMoves);
    }
}

// No recoil and no spread: numbers of the kind of weapon, which are there again when it is over.
void steadyAim() {
    Run r;
    r.play([&] {
        World& w = world();
        const bool hasBoxes = w.version.rows[static_cast<int>(Fact::RecoilBox)].address != 0;
        w.sheet[8] = 2.5f, w.sheet[19] = 1, w.sheet[20] = 7;
        for (int i = 4; i < 12; i++) w.box[i] = static_cast<float>(i);
        r.me().inHand = 0x362c337e;
        r.open(), r.to({"Weapons", "Aim", "No spread"}), r.frames(30);
        CHECK(w.sheet[8] == 0 && w.sheet[19] == 0 && w.sheet[20] == 7 && w.box[4] == 4);
        r.to({"No recoil"}), r.frames(30);
        for (int i = 4; i < 12; i++) CHECK(w.box[i] == (hasBoxes ? 0 : static_cast<float>(i)));
        r.to({"No spread"}), r.frames(10);
        CHECK(w.sheet[8] == 2.5f && w.sheet[19] == 1 && (w.box[5] == 0) == hasBoxes);
        r.to({"No recoil"}), r.frames(10);
        for (int i = 4; i < 12; i++) CHECK(w.box[i] == static_cast<float>(i));
        // Whoever leaves with it on leaves nothing behind either.
        r.to({"No spread"}), r.frames(30);
        CHECK(w.sheet[8] == 0);
    });
    CHECK(world().sheet[8] == 2.5f && world().sheet[19] == 1);
}

void bankVault() {
    Run r;
    r.play([&] {
        const bool knowsLayers = world().version.rows[static_cast<int>(Fact::DoorLayer)].address != 0;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        r.open(), r.to({"Travel", "Open the bank vault"}), r.frames(5);
        CHECK(r.shows("go near one first") && world().calls[Fact::DoorOpen] == 0);
        world().make(4, 0x88f8e77793317ce0, {105, 205, World::ground + 1}, 0, 3);
        world().vaultLocks[7] = 1;
        if (knowsLayers) world().vaultLocks[3] = 1;
        r.press(cross), r.frames(250);
        CHECK(world().isVaultOpen && world().calls[Fact::DoorOpen] == 2 && r.shows("open"));
        r.press(cross), r.frames(5);
        CHECK(r.shows("is open already") && world().calls[Fact::DoorOpen] == 2);
        world().isVaultOpen = false, world().vaultLocks[12] = 1; // one that nobody can take off
        r.press(cross), r.frames(400);
        CHECK(!world().isVaultOpen && r.shows("stays shut"));
    });
}

// The limits of a place are lifted by the game's own switch, and are there again afterwards.
void restrictedAreas() {
    Run r;
    r.play([&] {
        World& w = world();
        const bool canSee = w.version.rows[static_cast<int>(Fact::LimitsAreOff)].address != 0;
        w.limits = {5, 18, 64};
        r.open(), r.frames(60);
        CHECK(!w.limitsOff && w.calls[Fact::LimitsOff] == 0);
        r.to({"Travel", "No restricted areas"}), r.frames(200);
        CHECK(w.limitsOff && !r.shows("still there"));
        if (canSee) CHECK(w.calls[Fact::LimitsOff] == 1);
        // A script puts them back: not for long.
        w.limitsOff = false;
        if (canSee) w.var<uint8_t>(Fact::LimitsAreOff) = 0;
        r.frames(40);
        CHECK(w.limitsOff);
        r.press(cross), r.frames(20);
        CHECK(!w.limitsOff);
        // The story lifted them itself: that is not ours to undo.
        if (canSee) {
            w.limitsOff = true, w.var<uint8_t>(Fact::LimitsAreOff) = 1;
            r.press(cross), r.frames(60), r.press(cross), r.frames(20);
            CHECK(w.limitsOff);
            w.limitsOff = false, w.var<uint8_t>(Fact::LimitsAreOff) = 0;
        }
        // One that stays is told.
        w.stubborn = {33};
        r.press(cross);
        bool isTold = false;
        for (int i = 0; i < 40; i++) r.frames(5), isTold = isTold || r.shows("still there");
        CHECK(w.limitsOff && isTold);
    });
    CHECK(r.console.logHas("limits here: 5 18 64") && r.console.logHas("limits here, lifted: none") && r.console.logHas("limits here, lifted: 33"));
    CHECK(!world().limitsOff); // whoever leaves with it on leaves nothing behind
}

void carWorkshop() {
    Run r;
    r.play([&] {
        world().hasKit = true;
        const Handle car = r.drive();
        world().extra(car).velocity = {};
        auto& parts = world().extra(car).parts;
        parts.insert(0x22220001);
        r.open(), r.to({"My vehicle", "Car workshop"}), r.set("Kind", 1), r.frames(60);
        // Only the two kinds that it has, whichever way one turns.
        for (int i = 0; i < 4; i++) {
            r.set("Kind", 1), r.frames(3);
            CHECK(r.shows("Bonnet") || r.shows("Spoiler"));
            // What is on it already is shown before anything is changed.
            CHECK(r.shows(r.shows("Bonnet") ? "standard" : "1 / 2"));
        }
        if (!r.shows("Bonnet")) r.set("Kind", 1), r.frames(3);
        r.set("Part", 1), r.frames(3);
        CHECK(parts.contains(0x0010db33) && r.shows("Beefy Five Spoke Donk Rims, 1 / 3") && world().calls[Fact::CamShow] > 0);
        r.set("Part", 1), r.frames(3);
        CHECK(parts.contains(0x00436abe) && !parts.contains(0x0010db33));
        r.to({"Take it off"}), r.frames(3);
        CHECK(!parts.contains(0x00436abe));
        r.set("Kind", 1), r.set("Part", 1), r.frames(3);
        CHECK(parts.contains(0x22220002) && !parts.contains(0x22220001));
        r.to({"Max upgrades"}), r.frames(3);
        r.to({"Undo all changes"}), r.frames(3);
        CHECK(parts.contains(0x22220001) && !parts.contains(0x22220002) && !parts.contains(0x00436abe));
        r.frames(400);
        // The colour that it has, also when it was not ours, and on the next vehicle its own.
        parts.insert(0x79b22037), world().sit(world().player, {}), world().extra(car).driver = {}, r.frames(30);
        world().hasOwnBonnet = true;
        const Handle other = r.drive(0, {140, 200, World::ground + 0.6f});
        r.frames(30), r.set("Kind", 1), r.frames(3);
        if (!r.shows("Bonnet")) r.set("Kind", 1), r.frames(3);
        CHECK(r.shows("3 / 3")); // it came with that one
        r.to({"Take it off"}), r.frames(3);
        r.to({"Paint and lights"}), r.frames(5);
        CHECK(!r.shows("Orange"));
        world().sit(world().player, car), world().extra(car).driver = world().player, world().extra(other).driver = {}, r.frames(30);
        CHECK(r.shows("Orange"));
        r.set("Main colour", -1), r.frames(5);
        CHECK(parts.contains(0x28fca27b) && r.shows("Red"));
    });
}

void gunWorkshop() {
    Run r;
    r.play([&] {
        const auto part = [](uint32_t slot) { return world().gun.contains(slot) ? world().gun[slot] : 0; };
        r.open(), r.to({"Weapons", "Gun workshop"}), r.frames(40);
        CHECK(r.shows("take a gun in your hands"));
        r.me().inHand = 0x362c337e, r.frames(60);
        CHECK(r.shows("Sight") && r.shows("1 / 2"));
        r.set("Part", 1), r.frames(40);
        CHECK(part(1) == 0x20 && world().gunUsed.contains(0x20) && r.shows("Red Dot, 2 / 2") && world().calls[Fact::CamShow] > 0);
        // One that a gun can do without has "nothing" as well, a magazine does not.
        r.set("Part", 1), r.frames(40);
        CHECK(part(1) == 0 && r.shows("nothing"));
        r.set("Kind", 1), r.frames(5);
        CHECK(r.shows("Magazine") && r.shows("Magazine, 1 / 2"));
        r.to({"Take it off"}), r.frames(20);
        CHECK(part(2) == 0x30 && r.shows("it needs one"));
        r.set("Part", 1), r.frames(40);
        CHECK(part(2) == 0x38);
        r.set("Part", 1), r.frames(40);
        CHECK(part(2) == 0x30);
        r.set("Kind", 1), r.frames(5);
        CHECK(r.shows("Camo") && r.shows("nothing"));
        r.set("Part", 1), r.set("Kind", 1), r.set("Part", 1), r.frames(60);
        CHECK(part(0x06ff21b4) == 0x40 && part(0x02474cd2) == 0x50 && r.shows("Metal colour"));
        r.to({"Undo all changes"}), r.frames(60);
        CHECK(world().gun.size() == 2 && part(1) == 0x10 && part(2) == 0x30 && world().gunUsed.size() >= 2 && world().gunUsed.contains(0x10));
        const int lists = world().calls[Fact::GunBegin];
        world().gunRefuses = true;
        r.set("Part", 1), r.frames(60);
        CHECK(world().gun.size() == 2 && r.shows("the game refused that part") && world().calls[Fact::GunBegin] == lists + 1 && world().gunLists == 0);
        r.me().inHand = 0x99999999, r.frames(60);
        CHECK(r.shows("nothing fits this one"));
        r.drive(), r.set("Kind", 1), r.frames(5);
        CHECK(r.shows("get out of the vehicle first"));
    });
}

void doorsAndSwitches() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"My vehicle", "Doors and switches", "Engine off"}), r.frames(40);
        CHECK(world().extra(car).engine == 0 && world().calls[Fact::CarEngine] >= 1);
        r.to({"Engine off"});
        CHECK(world().extra(car).engine == 1);
        r.set("Lights", 2);
        CHECK(world().last[Fact::CarLights][2] == 2);
        r.to({"Alarm"});
        CHECK(world().last[Fact::CarAlarm][2] == 1);
        r.set("Rear left", 1);
        CHECK(world().last[Fact::CarDoorOpen][2] == 2 && r.shows("Open"));
        r.to({"Take the doors off", "Flat tyres"});
        CHECK(world().calls[Fact::CarDoorOff] == 6 && world().calls[Fact::CarTyrePop] == 8);
        world().sit(world().player, {}), world().extra(car).driver = {}, r.frames(40);
        CHECK(world().last[Fact::CarLights][2] == 0 && world().last[Fact::CarAlarm][2] == 0);
    });
}

void underWater() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(0, {4100, 200, World::sea});
        const auto at = [&] { return world().place(car); };
        r.open(), r.to({"My vehicle"}), r.set("Under water", 1), r.frames(400);
        CHECK(at().z < -28.5f && world().extra(car).engine == 1 && world().calls[Fact::Breath] > 3);
        const V from = at();
        world().stick[5] = 255, r.frames(300), world().stick[5] = 0;
        CHECK(at().y > from.y + 40 && at().z < -28.5f);
        r.set("Under water", 1), world().stick[1] = 255, r.frames(250);
        CHECK(at().z > -20 && at().z < World::sea), r.frames(600);
        CHECK(at().z < World::sea + 0.5f); // never flies out of the water
        world().stick[1] = 128, r.set("Under water", -2), r.frames(20);
        CHECK(static_cast<int64_t>(world().last[Fact::StaySeated][2]) == 0);
    });
}

void ufo() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open(), r.to({"Toys", "Flying car", "UFO"}), r.frames(400);
        CHECK(world().count(4) == 10 && world().extra(car).alpha == 0);
        int attached = 0;
        for (const Handle h : world().all(4)) attached += world().extra(h).attachedTo == car && !world().extra(h).isSolidWhenAttached;
        CHECK(attached == 10);
        world().stick[1] = 255, r.frames(180), world().stick[1] = 128, r.frames(30);
        const V up = world().place(car);
        CHECK(up.z > World::ground + 10);
        const Handle below = r.traffic(up.x + 1, up.y + 1);
        world().buttons = l3, r.frames(200);
        CHECK(world().place(below).z > World::ground + 5 && world().place(below).z < world().place(car).z);
        world().buttons = 0, r.to({"UFO"}), r.frames(60);
        CHECK(world().count(4) == 0 && world().extra(car).alpha == 255);
    });
}

void chaos() {
    Run r;
    r.play([&] {
        world().mayAttackMe = true, world().noModel = {0xfbc06c02c6060292, 0x45ab7e764ce674a0, 0xcf33e8150110e5c8}; // only people of the street here
        world().setPlace(world().player, {100, 200, World::ground + 1});
        std::vector<Handle> people, cars;
        for (int i = 0; i < 12; i++) people.push_back(world().make(3, 0x3333333333333333, {90 + 3 * static_cast<float>(i), 225, World::ground + 1}, 0, 3));
        for (int i = 0; i < 8; i++) cars.push_back(r.traffic(70 + 8 * static_cast<float>(i), 235));
        const auto count = [](const std::vector<Handle>& list, auto what) { return std::ranges::count_if(list, [&](Handle h) { return world().memory(h) && what(world().extra(h), world().place(h)); }); };
        r.open();
        r.to({"Chaos", "Zombies"}), r.frames(500);
        CHECK(count(people, [](Extra& e, V) { return e.isDrunk && e.isCalm && (e.fights.low || e.follows.low); }) == 12 && r.shows("ZOMBIES"));
        CHECK(count(people, [](Extra& e, V) { return e.fights == world().player || e.follows == world().player; }) >= 3);
        r.to({"Zombies"}), r.frames(100);
        CHECK(count(people, [](Extra& e, V) { return e.isDrunk || e.isCalm || e.fights.low; }) == 0);

        r.to({"Riot"}), r.frames(500);
        CHECK(count(people, [](Extra& e, V) { return (e.fights.low || e.follows.low) && !(e.fights == world().player); }) == 12);
        CHECK(world().calls[Fact::WeaponEquipB] >= 3);
        r.to({"Riot"}), r.frames(300);

        r.set("Black hole / magnet", 1), r.frames(500);
        CHECK(count(cars, [](Extra&, V v) { return v.z > World::ground + 5; }) >= 7);
        r.set("Black hole / magnet", -1), r.frames(500);
        CHECK(count(cars, [](Extra&, V v) { return v.z < World::ground + 1; }) == 8);
        for (size_t i = 0; i < cars.size(); i++) world().setPlace(cars[i], {70 + 8 * static_cast<float>(i), 235, World::ground + 0.6f}), world().extra(cars[i]).velocity = {};
        r.to({"No gravity"}), r.frames(400);
        CHECK(count(cars, [](Extra&, V v) { return v.z > World::ground + 1.5f && v.z < World::ground + 25; }) >= 6);
        r.to({"No gravity"}), r.frames(300);

        const int before = world().count(3);
        r.go({"Chaos", "Fun", "Raining animals"}), r.frames(500);
        CHECK(world().count(3) >= before + 3 && world().count(3) <= before + 17);
        r.to({"Raining animals"}), r.frames(100);
        CHECK(world().count(3) == before);

        for (size_t i = 0; i < cars.size(); i++) world().setPlace(cars[i], {70 + 8 * static_cast<float>(i), 235, World::ground + 0.6f}), world().extra(cars[i]).velocity = {};
        for (size_t i = 0; i < people.size(); i++) world().setPlace(people[i], {90 + 3 * static_cast<float>(i), 225, World::ground + 1}), world().extra(people[i]).velocity = {};
        r.go({"Chaos", "All at once", "Set it all on fire"}), r.frames(100);
        CHECK(count(cars, [](Extra& e, V) { return e.isBurning; }) == 8 && count(people, [](Extra& e, V) { return e.isBurning; }) == 12 && !r.me().isBurning);
        r.to({"Blow it all up"}), r.frames(150);
        CHECK(count(cars, [](Extra& e, V) { return e.isDead; }) == 8);
        r.to({"Clear the street"}), r.frames(400);
        CHECK(world().count(2) == 0 && world().count(3) == before - 12);
    });
}

// What the check of 29 December found. Each one failed before it was repaired.
void allOff() {
    Run r;
    r.play([&] {
        world().noModel = {0xfbc06c02c6060292, 0x45ab7e764ce674a0, 0xcf33e8150110e5c8}; // only people of the street here
        world().mayAttackMe = true;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const Handle car = r.drive();
        r.open();
        r.to({"Spawn a vehicle", "Convoy"}), r.set("How many", 3), r.to({"Call the convoy"}), r.frames(900), r.back(2);
        world().sit(world().player, {}), world().setPlace(world().player, {100, 200, World::ground + 1}), world().destroy(car);
        const int before = world().count(3) - 6;
        r.to({"People", "Bodyguards", "Call them"}), r.frames(400), r.back(2);
        r.to({"People", "Enemies"}), r.set("How many", 8), r.to({"Send a squad"}), r.frames(500), r.back();
        std::vector<Handle> people;
        for (int i = 0; i < 12; i++) people.push_back(world().make(3, 0x3333333333333333, {90 + 3 * static_cast<float>(i), 225, World::ground + 1}, 0, 3));
        r.go({"Chaos", "Zombies"}), r.frames(400);
        CHECK(world().count(2) == 6 && std::ranges::count_if(people, [](Handle h) { return world().extra(h).isDrunk; }) == 12);
        r.go({"Settings", "Turn everything off"}), r.frames(3);
        CHECK(world().count(2) == 6); // it asks first
        r.press(cross), r.frames(200);
        CHECK(world().count(2) == 0 && world().count(3) == before + 12);
        for (const Handle h : people) CHECK(!world().extra(h).isDrunk && !world().extra(h).isCalm && !world().extra(h).fights.low);
    });
}

void cancelledInTime() {
    Run r;
    const int people = world().count(3);
    r.play([&] {
        world().mayAttackMe = true;
        const Handle car = r.drive();
        r.open();
        // Nothing of it comes, however early it is called off.
        r.to({"Spawn a vehicle", "Convoy"}), r.find("Call the convoy"), r.press(cross), r.find("Delete"), r.press(cross), r.frames(600);
        CHECK(world().count(2) == 1 && world().count(3) == people);
        r.back(2);
        world().sit(world().player, {}), world().extra(car).driver = {}, world().setPlace(world().player, {130, 200, World::ground + 1});
        r.to({"People", "Bodyguards"}), r.find("Call them"), r.press(cross), r.back(), r.to({"Your people"}), r.find("Remove everybody"), r.press(cross), r.press(cross), r.frames(600);
        CHECK(world().count(3) == people);
        r.go({"World and time", "Build", "Categories", "Ramps"}), r.press(cross), r.back(2), r.find("Delete all"), r.press(cross), r.press(cross), r.frames(300);
        CHECK(world().count(4) == 0);
        r.go({"People", "Enemies"}), r.find("Send a squad"), r.press(cross), r.frames(8), r.find("Remove"), r.press(cross), r.frames(300);
        CHECK(world().count(3) == people);
        r.go({"Games and jobs", "Survival"}), r.frames(900);
        CHECK(world().count(3) > people && r.shows("WAVE"));
        r.to({"Survival"}), r.frames(60);
    });
}

void nobodyThere() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        r.open(), r.to({"Me", "Clothes", "Single clothes"}), r.set("Kind", 1), r.set("Piece", 1), r.frames(60);
        const Handle me = world().player;
        auto& loading = world().var<int32_t>(Fact::Loading);
        // Loading, and the body is gone; then a moment without any player at all.
        loading = 1, world().player = {}, r.frames(60);
        CHECK(world().shownFigures() == 0);
        world().buttons = cross, r.frames(5);
        CHECK(world().seenByGame == cross); // the game has its buttons back
        world().buttons = 0, r.frames(5);
        const int worn = world().calls[Fact::Wear];
        loading = 0, r.frames(60);
        world().player = me, r.frames(60);
        CHECK(world().shownFigures() > 0 && r.shows("Colour") && world().calls[Fact::Wear] == worn);
    });
}

void settingsAreKept() {
    { // from a later build: what this one does not know stays
        Run r;
        const std::vector<uint8_t> more = {1, 2, 3, 4, 5, 6, 7, 8};
        chancla::Saved s;
        std::memcpy(&s, r.disk.data(), sizeof s);
        s.car[2].model = 0x1111111111111111, s.bytes = sizeof s + 8;
        r.disk.assign(reinterpret_cast<uint8_t*>(&s), reinterpret_cast<uint8_t*>(&s) + sizeof s), r.disk.insert(r.disk.end(), more.begin(), more.end());
        s.check = chancla::Saved::sumOf(r.disk.data(), s.bytes), std::memcpy(r.disk.data(), &s, 16);
        r.play([&] { r.open(), r.to({"Settings"}), r.set("Colour", 1), r.frames(100); });
        CHECK(r.disk.size() == sizeof s + 8 && std::equal(more.begin(), more.end(), r.disk.end() - 8) && chancla::Saved::isLonger(r.disk.data(), r.disk.size()));
        std::memcpy(&s, r.disk.data(), sizeof s);
        CHECK(s.car[2].model == 0x1111111111111111 && s.option[1] == 1);
    }
    { // damaged: put aside, never thrown away
        Run r;
        r.disk[500] ^= 1;
        const auto before = r.disk;
        r.play([&] { r.open(), r.frames(20); });
        CHECK(r.console.aside == before && r.console.noticeHas("put aside"));
    }
}

void twoFromTheGarage() {
    Run r;
    chancla::Saved s;
    std::memcpy(&s, r.disk.data(), sizeof s);
    s.option[7] = s.option[8] = 0; // stand beside them, and both stay
    s.car[0].model = 0x1111111111111111, s.car[0].parts = 1, s.car[0].part[0] = 0xaaaa1111;
    s.car[1].model = 0x2222222222222222, s.car[1].parts = 1, s.car[1].part[0] = 0xbbbb2222;
    s.seal(), std::memcpy(r.disk.data(), &s, sizeof s);
    r.play([&] {
        r.open(), r.to({"Spawn a vehicle", "My garage"});
        r.find("Car 1"), r.press(cross), r.press(down, 2), r.press(cross), r.frames(400);
        CHECK(world().count(2) == 2);
        for (const Handle h : world().all(2)) {
            const bool isFirst = world().modelOf(h) == 0x1111111111111111;
            CHECK(world().extra(h).parts.contains(isFirst ? 0xaaaa1111 : 0xbbbb2222) && !world().extra(h).parts.contains(isFirst ? 0xbbbb2222 : 0xaaaa1111));
        }
    });
}

void behindTheDead() {
    Run r;
    r.play([&] {
        world().noModel = {0xfbc06c02c6060292, 0x45ab7e764ce674a0, 0xcf33e8150110e5c8}; // only people of the street here
        world().mayAttackMe = true;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        std::vector<Handle> people;
        for (int i = 0; i < 6; i++) world().extra(world().make(3, 0x3333333333333333, {98 + static_cast<float>(i), 203, World::ground + 1}, 0, 3)).isDead = true;
        for (int i = 0; i < 12; i++) people.push_back(world().make(3, 0x3333333333333333, {90 + 3 * static_cast<float>(i), 225, World::ground + 1}, 0, 3));
        r.open(), r.to({"Chaos", "Zombies"}), r.frames(400);
        for (const Handle h : people) CHECK(world().extra(h).isDrunk);
        r.to({"Zombies"}), r.frames(200);
        r.go({"World and time", "Streets", "Everybody runs"}), r.frames(300);
        for (const Handle h : people) CHECK(world().extra(h).isFleeing);
        r.to({"Everybody runs"}), r.frames(100);
        // Drivers are of the traffic. The walkers behind them go.
        for (int i = 0; i < 20; i++) world().sit(world().make(3, 0x3333333333333333, {95, 205, World::ground + 1}, 0, 3), r.traffic(85 + 1.5f * static_cast<float>(i), 210));
        r.set("People", -4), r.frames(400);
        for (const Handle h : people) CHECK(!world().memory(h));
        CHECK(world().count(2) == 20);
    });
}

// Two powers that want the same thing, and what is left when one of them ends.
void powersThatMeet() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const Handle me = world().player;
        // God mode and no clip on, then somebody else: one's own body stays held and safe.
        const Handle other = world().make(3, 0x3333333333333333, {100, 210, World::ground + 1}, 0, 3);
        r.open(), r.go({"Me", "God mode"});
        lookTo(0, 14, -2);
        r.go({"People", "Possess someone", "Possess who I look at"}), r.frames(150);
        CHECK(world().player == other && world().extra(me).isInvincible && world().extra(me).isFrozen);
        // The story calls: back into it.
        world().var<uint8_t>(Fact::Mission) = 1, r.frames(20);
        CHECK(world().player == me && !world().extra(me).isFrozen);
        world().var<uint8_t>(Fact::Mission) = 0, r.frames(120);
        // The story gives the player another character meanwhile: the old one is free.
        world().setPlace(other, {100, 210, World::ground + 1}), world().setPlace(me, {100, 200, World::ground + 1});
        r.to({"Possess who I look at"}), r.frames(150);
        CHECK(world().player == other);
        const Handle lucia = world().make(3, 0x6b13b6b43f959856, {130, 200, World::ground + 1}, 0, 7);
        world().player = lucia, r.frames(30);
        CHECK(world().player == lucia && !world().extra(me).isFrozen && !world().extra(me).isInvincible);
        world().player = me, r.back(2);
        r.go({"Me", "God mode"});

        // No clip accepts that somebody else moved the player, and lets nobody fall to death.
        r.go({"Me", "Superpowers", "No clip"}), r.go({"Travel", "Places"}), r.press(cross), r.frames(20), r.press(cross), r.frames(800); // no ground is found there, which takes a while
        const V p = world().place(me);
        CHECK(std::hypot(p.x - 100, p.y - 200) > 50);
        r.back(3);
        world().setPlace(me, {200, 200, World::ground + 80}), r.frames(10);
        r.go({"Me", "Superpowers", "No clip"}), r.frames(3);
        CHECK(r.me().flags[1049] && world().place(me).z > World::ground + 60); // nothing happens to whoever falls with this one
        r.frames(400);
        CHECK(world().place(me).z < World::ground + 1.6f && !r.me().isFrozen);
        r.back(2);

        // Dominoes stand still already. Time stop must not let go of them.
        r.go({"Toys", "Dominoes", "Build"}), r.frames(500);
        const auto standing = [] { return std::ranges::count_if(world().all(2), [](Handle h) { return world().extra(h).isFrozen; }); };
        const auto before = standing();
        r.go({"World and time", "Time stop"}), r.frames(100), r.to({"Time stop"}), r.frames(60);
        CHECK(before == 12 && standing() == 12);
        r.go({"Toys", "Dominoes", "Delete"}), r.frames(60);

        // A moment brings its own stars and weather, fewer than now as well.
        world().stars = 0;
        r.go({"World and time", "Sky and sea"}), r.set("Weather", 3), r.back(2);
        r.go({"World and time", "Moments"}), r.find("Moment 1"), r.press(cross), r.frames(20);
        world().stars = 3;
        r.back(2), r.go({"World and time", "Sky and sea"}), r.set("Weather", 2), r.back(2);
        r.go({"World and time", "Moments"}), r.find("Moment 1"), r.press(cross), r.frames(400);
        CHECK(world().stars == 0);
        r.back(2), r.go({"World and time", "Sky and sea"}), CHECK(r.shows("Overcast")), r.set("Weather", -3), r.back(2);

        // What was chosen for one vehicle does not go onto the next one.
        const Handle a = r.drive();
        r.go({"My vehicle", "Car workshop", "Stance"}), r.set("Height", 5), r.frames(5);
        world().sit(me, {}), world().extra(a).driver = {};
        const Handle b = r.drive(0, {140, 200, World::ground + 0.6f});
        r.frames(20), r.set("Camber", 1), r.frames(5);
        CHECK(world().extra(b).parts.size() == 1);
    });
}

int quickNumber(const std::string& page, const std::string& row) {
    uint32_t h = 0;
    const auto more = [&](const std::string& t) { for (const char c : t) h += static_cast<uint8_t>(std::tolower(c)), h += h << 10, h ^= h >> 6; h += h << 3, h ^= h >> 11, h += h << 15; };
    more(page), more(row);
    return static_cast<int>(h);
}
// What was set in build 15 works in the new places too.
void movedRows() {
    Run r;
    chancla::Saved s;
    std::memcpy(&s, r.disk.data(), sizeof s);
    s.option[20] = quickNumber("Me", "Fill the vest"), s.option[21] = quickNumber("Toys", "Time stop"), s.option[22] = quickNumber("Moments", "Replace 1");
    s.look[0] = {0x3333333333333333, 77, 0}, s.look[4] = {0x4444444444444444, 0, 0};
    const auto size = static_cast<uint32_t>(offsetof(chancla::Saved, dress) + 4 * sizeof(chancla::SavedDress)); // as build 15 wrote it
    s.bytes = size, s.check = s.sum(size);
    r.disk.assign(reinterpret_cast<uint8_t*>(&s), reinterpret_cast<uint8_t*>(&s) + size);
    r.play([&] {
        world().buttons = r1, r.frames(3), world().buttons = r1 | right, r.frames(4), world().buttons = 0, r.frames(20);
        CHECK(r.shows("TIME STANDS STILL"));
        world().buttons = r1, r.frames(3), world().buttons = r1 | right, r.frames(4), world().buttons = 0, r.frames(20);
        r.open(), r.to({"Settings", "Buttons", "Quick buttons"});
        CHECK(r.shows("Armour") && r.shows("Time stop") && r.shows("free"));
        // A grey row says why, and that is no problem to report.
        r.go({"My vehicle", "Repair"}), r.frames(3);
        CHECK(r.shows("Sit in a vehicle first") && !r.console.logHas("N1"));
        const Handle car = r.drive();
        r.frames(60), r.to({"Repair"});
        CHECK(world().calls[Fact::CarFix] == 1 && car.low);
        // A page opens where it was left.
        r.find("Under water"), r.back(), r.to({"My vehicle"});
        CHECK(world().chosenRow() == "Under water");
        // Nothing that cannot be undone at the first press.
        r.go({"Games and jobs", "My records", "Clear all records"}), r.frames(3);
        CHECK(r.shows("press again"));
        r.frames(300), r.press(cross), r.frames(3);
        CHECK(r.shows("press again")); // too late, so it asks once more
        r.press(cross), r.frames(3);
        CHECK(r.shows("start again"));
    });
    // The names of 1.2.0, on pages that have another name too.
    Run later;
    std::memcpy(&s, later.disk.data(), sizeof s);
    s.option[20] = quickNumber("Run and jump", "Never falls over"), s.option[21] = quickNumber("Your vehicles", "Take it away"), s.option[22] = quickNumber("This car", "God mode for it");
    s.seal(), std::memcpy(later.disk.data(), &s, sizeof s);
    later.play([&] {
        later.open(), later.to({"Settings", "Buttons", "Quick buttons"});
        CHECK(later.shows("No ragdoll") && later.shows("Delete") && later.shows("Vehicle god mode"));
    });
    const chancla::Saved now = r.kept();
    CHECK(now.look[0].model == 0 && now.look[4].model == 0 && now.dress[0].model == 0x3333333333333333 && now.dress[0].outfit == 77 && now.dress[1].model == 0x4444444444444444 && now.option[22] == 0);
}

// Whoever had the list until 1.2.0 gets the panel once, and can go back for good.
void newLookOnce() {
    Run r(Run::list);
    chancla::Saved s;
    std::memcpy(&s, r.disk.data(), sizeof s);
    s.isPanelKnown = 0, s.seal(), std::memcpy(r.disk.data(), &s, sizeof s);
    r.play([&] {
        CHECK(r.shows("New look") || r.shows("NEW LOOK"));
        r.open(), CHECK(world().chosenRow() == "Toys" && r.shows("Search the whole menu"));
        r.to({"Settings"}), r.set("Look", -1), r.frames(20);
        CHECK(r.shows("SETTINGS"));
    });
    CHECK(r.kept().option[0] == Run::list && r.kept().isPanelKnown == 1);
    Run again;
    again.disk = r.disk;
    again.play([&] { again.open(), CHECK(again.shows("TOYS") && again.kept().option[0] == Run::list); });
    Run deck(Run::deck); // somebody who chose another one keeps it
    std::memcpy(&s, deck.disk.data(), sizeof s);
    s.isPanelKnown = 0, s.seal(), std::memcpy(deck.disk.data(), &s, sizeof s);
    deck.play([&] { deck.open(), CHECK(deck.shows("MOVE")); });
}

void enemies() {
    Run r;
    r.play([&] {
        world().mayAttackMe = true;
        const int before = world().count(3);
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const auto fighting = [] { std::vector<Handle> all; for (const Handle h : world().all(3)) if (world().extra(h).fights == world().player && !world().extra(h).isDead) all.push_back(h); return all; };
        r.open();
        r.to({"World and time", "Police on the map"}), r.frames(60);
        r.go({"People", "Enemies", "Send a squad"}), r.frames(300);
        CHECK(fighting().size() == 4 && world().blips.size() == 4 && world().calls[Fact::WeaponEquipB] == 4);
        r.to({"Remove"}), r.frames(10);
        CHECK(world().count(3) == before && world().blips.empty());
        r.go({"Games and jobs", "Survival"}), r.frames(750);
        CHECK(fighting().size() == 3 && r.shows("WAVE"));
        for (const Handle h : fighting()) world().extra(h).isDead = true;
        r.frames(20), CHECK(world().blips.empty());
        r.frames(700);
        CHECK(fighting().size() == 5);
        r.me().isDead = true, r.frames(30);
        CHECK(r.shows("SURVIVED") || r.shows("RECORD"));
        r.me().isDead = false, r.frames(900);
        CHECK(world().count(3) == before);
    });
    CHECK(r.kept().record[13] == 1);
}

void games() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"Games and jobs"}), r.set("Gates", -1), r.to({"Checkpoint race"}), r.frames(60);
        CHECK(world().extra(car).isFrozen && world().blips.size() == 1);
        r.frames(200);
        CHECK(!world().extra(car).isFrozen && world().count(4) == 1);
        for (int i = 0; i < 5; i++) {
            const V gate = world().place(world().all(4)[0]);
            CHECK(std::hypot(gate.x - world().place(car).x, gate.y - world().place(car).y) > 80);
            world().setPlace(car, {gate.x, gate.y, World::ground + 0.6f}), r.frames(90);
        }
        CHECK(world().count(4) == 0 && world().blips.empty());

        world().setPlace(car, {100, 200, World::ground + 0.6f});
        r.to({"Drift points", "Stunt points", "Top speed"});
        for (int i = 0; i < 200; i++) world().extra(car).velocity = {12, 12, 0}, r.frames(1); // it points north and goes north-east
        world().extra(car).velocity = {}, r.frames(120);
        world().setPlace(car, {100, 200, World::ground + 20}), world().extra(car).velocity = {0, 20, 8}, r.frames(260);
    });
    const auto k = r.kept();
    printf("      games: race %.0f km/h, drift %.0f, stunt %.0f, speed %.0f\n", k.record[14], k.record[10], k.record[11], k.record[12]);
    CHECK(k.record[14] > 50 && k.record[10] > 300 && k.record[11] > 200 && k.record[12] > 60);
}

// In a two-seater only one of them finds a seat. The places outside stay empty. With a back, all three sit.
void guardsInTwoSeater() {
    for (const bool hasBack : {false, true}) {
        Run r;
        r.play([&] {
            const Handle car = r.drive();
            world().enterWorks = true, world().hasBackSeats = hasBack;
            r.open(), r.to({"People", "Bodyguards", "Call them"}), r.frames(1500);
            const auto& guests = world().extra(car).guests;
            const bool knowsSeats = world().version.rows[static_cast<uint32_t>(Fact::CarSeating)].address != 0;
            CHECK(guests[0].low != 0);
            CHECK((guests[1].low != 0) == (hasBack || !knowsSeats) && (guests[2].low != 0) == (hasBack || !knowsSeats));
        });
    }
}

// People who want a ride: found, fetched, driven, paid for. And everything that can go wrong with one.
void taxiJob() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        world().enterWorks = true;
        std::vector<Handle> walkers;
        const auto somebody = [&](float x, float y) { walkers.push_back(world().make(3, 0x3333333333333333, {std::round(x / 50) * 50 + 5, y, World::ground + 1}, 0, 3)); }; // beside a road
        const auto waits = [&] { // whoever the game was asked to keep
            for (const Handle h : walkers)
                if (world().memory(h) && world().extra(h).isKept) return h;
            return Handle();
        };
        const auto rideTo = [&](V to) { world().setPlace(car, {to.x, to.y, World::ground + 0.6f}), world().extra(car).velocity = {}; };
        const auto isIn = [&](Handle h) { return world().carOf(h) == car; };
        // Without a back, the further seats are outside. Not known in the older version: then it is always the front.
        const auto seatOf = [&](Handle h) { for (size_t i = 0; i < 3; i++) if (world().extra(car).guests[i] == h) return static_cast<int>(i); return -1; };
        const bool knowsSeats = world().version.rows[static_cast<uint32_t>(Fact::CarSeating)].address != 0;
        world().last[Fact::WaypointSet] = {}, world().waypoint = {};
        const auto fetch = [&]() -> Handle {
            const V at = world().place(car);
            somebody(at.x, at.y + 150);
            for (int i = 0; i < 600 && !waits().low; i++) r.frames(1);
            const Handle h = waits();
            if (!CHECK(h.low && world().waypoint)) return h;
            const V where = world().place(h);
            CHECK(std::hypot(where.x - world().waypoint->x, where.y - world().waypoint->y) < 1);
            rideTo({where.x + 8, where.y});
            for (int i = 0; i < 1200 && !(isIn(h) && world().waypoint && r.shows("TO GO")); i++) r.frames(1);
            CHECK(isIn(h) && world().waypoint);
            return h;
        };
        r.open(), r.to({"Games and jobs", "Taxi", "Taxi job"});
        r.frames(60);
        CHECK(r.shows("LOOKING") || r.shows("looking"));
        std::set<std::string> wishes;
        int paid = 0;
        for (int i = 0; i < 14; i++) {
            const Handle h = fetch();
            for (const char* line : {"no hurry", "step on it", "scare me", "slowly please"}) if (r.shows(line)) wishes.insert(line);
            if (!world().waypoint || !h.low) break;
            CHECK(seatOf(h) == (world().hasBackSeats && knowsSeats ? 1 : 0)); // they come from the left
            world().hasBackSeats = i % 2, world().hasBackDoors = i % 3, world().alwaysPullsOut = i > 10;
            const V goal = *world().waypoint;
            CHECK(std::hypot(goal.x - world().place(car).x, goal.y - world().place(car).y) > 140);
            const int before = world().calls[Fact::MoneyGive];
            rideTo(goal);
            for (int k = 0; k < 900 && isIn(h); k++) r.frames(1);
            r.frames(20);
            paid += world().calls[Fact::MoneyGive] - before;
            CHECK(!isIn(h) && r.shows("FARE") && !world().extra(h).isKept && world().letGo.contains(h) && !world().waypoint && !world().extra(h).isCalm);
            r.frames(320);
        }
        CHECK(paid == 14 && wishes.size() >= 3 && world().pulledOut <= 3);
        world().alwaysPullsOut = false, world().hasBackDoors = true;

        // The driver leaves for good: no money.
        Handle h = fetch();
        const int before = world().calls[Fact::MoneyGive];
        world().sit(world().player, {}), r.frames(60);
        CHECK(isIn(h) && (r.shows("BACK TO YOUR CUSTOMER")));
        r.frames(2000);
        CHECK(!isIn(h) && !world().extra(h).isKept && world().calls[Fact::MoneyGive] == before);
        world().sit(world().player, car), r.frames(320);
        // The customer dies on the way.
        h = fetch(), world().extra(h).isDead = true, r.frames(20);
        CHECK(!isIn(h) && !world().waypoint && !world().extra(h).isKept && r.shows("pays nothing any more"));
        r.frames(320);
        // And one who is gone altogether.
        h = fetch(), world().extra(car).guests = {}, world().destroy(h), r.frames(400);
        // Another one, please.
        h = fetch(), r.to({"Another customer"}), r.frames(5);
        CHECK(!isIn(h) && !world().waypoint);
        r.frames(200);
        // Nobody can sit anywhere.
        world().extra(car).guests = {car, car, car};
        const V at = world().place(car);
        somebody(at.x, at.y + 150);
        for (int i = 0; i < 600 && !waits().low; i++) r.frames(1);
        h = waits(), rideTo(world().place(h)), r.frames(30);
        CHECK(!isIn(h) && r.shows("no free seat"));
        world().extra(car).guests = {};
        r.back(), r.go({"Games and jobs", "Taxi", "Taxi job"}), r.frames(5);
        CHECK(!waits().low && !world().waypoint && world().blips.empty() && (r.shows("SHIFT") || r.shows("shift")));
        r.frames(200);

        // A waypoint of the player's own comes back afterwards, and one set meanwhile stays.
        static uint8_t mark[0x200];
        const float own[2] = {1500, -900};
        std::memcpy(mark + 0xd0, own, 8), world().var<uint8_t*>(Fact::Waypoint) = mark;
        r.to({"Taxi job"}), h = fetch();
        r.to({"Taxi job"}), r.frames(5);
        CHECK(!isIn(h) && world().waypoint && world().waypoint->x == 1500 && world().waypoint->y == -900);
        // Ordered as variations: a company that is a whole vehicle, one that goes onto the clean taxi, one onto the plain vehicle.
        const auto brought = [&] {
            const auto before = world().all(2);
            r.to({"Bring me a taxi"}), r.frames(60);
            Handle made;
            for (const Handle c : world().all(2)) if (std::ranges::find(before, c) == before.end()) made = c;
            return made;
        };
        const auto isMadeOf = [&](Handle c, uint64_t model, std::array<uint32_t, 3> looks) { return c.low && world().modelOf(c) == model && world().extra(c).looks == looks; };
        CHECK(isMadeOf(brought(), 0xbf0a70c52349c98f, {0x9df1da5c, 0, 0}));
        CHECK(isMadeOf(brought(), 0xafb9906d03f76a66, {0x3277d47d, 0x27d61769, 0}));
        CHECK(isMadeOf(brought(), 0xbcaf15c845737bdd, {0xfa671efe, 0xa04b9dd2, 0x9a557cd4}));
        // When the game does not know them, the plain vehicle comes, a second later.
        world().knowsVariations = false;
        CHECK(isMadeOf(brought(), 0xbf0a70c52349c98f, {0, 0, 0}));
    });
    CHECK(r.kept().record[15] > 14 * 40);
}

// Robbers who need a driver: picked up, the police shaken off, brought to the hideout, paid for. And what can go wrong.
void getawayJob() {
    Run r;
    r.play([&] {
        Handle car = r.drive();
        world().enterWorks = true;
        // Where the further seats are is not known in the older version: then only the front one is used.
        const long all = world().version.rows[static_cast<uint32_t>(Fact::CarSeating)].address ? 3 : 1;
        world().hasBackSeats = true;
        const auto robbers = [&] {
            std::vector<Handle> those;
            for (const Handle h : world().all(3)) if (!(h == world().player) && world().extra(h).isKept) those.push_back(h);
            return those;
        };
        const auto inside = [&] { return std::ranges::count_if(robbers(), [&](Handle h) { return world().carOf(h) == car; }); };
        const auto rideTo = [&](V to) { world().setPlace(car, {to.x, to.y, World::ground + 0.6f}), world().extra(car).velocity = {}; };
        const auto until = [&](int most, auto what) { for (int i = 0; i < most && !what(); i++) r.frames(1); return CHECK(what()); };
        world().last[Fact::WaypointSet] = {}, world().waypoint = {};
        const auto pickUp = [&](int stars) {
            if (!until(900, [&] { return world().waypoint.has_value(); })) return;
            const V to = *world().waypoint;
            CHECK(std::hypot(to.x - world().place(car).x, to.y - world().place(car).y) > 140 && robbers().empty());
            rideTo({to.x, to.y + 60}), until(300, [&] { return static_cast<long>(robbers().size()) == all; });
            CHECK(world().stars == 0);
            rideTo(to);
            until(900, [&] { return inside() == all; });
            until(300, [&] { return world().stars == stars && !world().waypoint; });
            r.frames(120), CHECK(r.shows("YOUR SHARE")); // the stars are looked at once more
        };
        const auto deliver = [&] {
            world().stars = 0;
            if (!until(900, [&] { return world().waypoint.has_value(); })) return;
            const int before = world().calls[Fact::MoneyGive];
            rideTo(*world().waypoint);
            until(900, [&] { return world().calls[Fact::MoneyGive] > before; });
            r.frames(10), CHECK(robbers().empty() && inside() == 0 && !world().waypoint && world().blips.empty());
        };
        r.open(), r.to({"Games and jobs", "Getaway driver", "Getaway job"});
        for (const int stars : {2, 3, 4, 5, 5}) world().hasBackDoors = stars != 3, pickUp(stars), deliver();
        CHECK(!world().pulledOut);
        // The police are there again on the way to the hideout.
        pickUp(5), world().stars = 0, until(900, [&] { return world().waypoint.has_value(); });
        world().stars = 2, r.frames(10), CHECK(!world().waypoint && r.shows("not with the police"));
        // Another vehicle on the way: they come along.
        const Handle other = r.traffic(world().place(car).x + 5, world().place(car).y);
        world().sit(world().player, {}), r.frames(30), CHECK(r.shows("BACK TO THE ROBBERS"));
        world().sit(world().player, other), car = other;
        until(900, [&] { return inside() == all; });
        // A hit costs money. One dies, and the others go on.
        world().extra(car).velocity = {0, 30, 0}, r.frames(5), world().extra(car).velocity = {}, r.frames(5);
        if (all > 1) world().extra(robbers().at(0)).isDead = true, r.frames(5), CHECK(r.shows("one of them is dead") && inside() == all - 1);
        deliver();
        // All of them die: it begins again with few stars.
        pickUp(5);
        for (const Handle h : robbers()) world().extra(h).isDead = true;
        r.frames(5), CHECK(robbers().empty() && r.shows("nobody is left"));
        world().stars = 0;
        // Left alone for too long.
        pickUp(2), world().sit(world().player, {}), r.frames(2600), CHECK(robbers().empty());
        world().stars = 0, world().sit(world().player, car);
        // As many stars as were chosen. Then it is over in the middle of it.
        r.set("Police", 3), pickUp(4);
        r.to({"Getaway job"}), r.frames(5);
        CHECK(robbers().empty() && !world().waypoint && world().blips.empty());
        world().stars = 0, r.frames(300);
        // One job at a time.
        r.to({"Getaway job"}), r.back(), r.to({"Taxi", "Taxi job"}), r.frames(10), r.back(), r.to({"Getaway driver"});
        CHECK(r.shows("start") && !r.shows("$0"));
    });
    CHECK(r.kept().moreRecords[1] > 3000);
}

void lockedDoors() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const uint64_t doorKey = chancla::tables::objectRows[0].key;
        uint64_t gate = 0;
        for (const auto& o : chancla::tables::objectRows) if (std::strcmp(chancla::tables::pool + chancla::tables::objectGroups[o.group], "Doors and windows") == 0) gate = o.key;
        const Handle door = world().make(4, gate, {100, 203, World::ground}, 0, 3), ramp = world().make(4, doorKey, {102, 201, World::ground}, 0, 3);
        r.open();
        r.to({"Travel", "Walk through doors"}), r.frames(40);
        CHECK(!world().extra(door).hasCollision && world().extra(ramp).hasCollision);
        world().setPlace(world().player, {100, 220, World::ground + 1}), r.frames(40);
        CHECK(world().extra(door).hasCollision && world().extra(door).alpha == 255);
        world().setPlace(world().player, {100, 201, World::ground + 1}), r.frames(40);
        CHECK(!world().extra(door).hasCollision);
        r.to({"Walk through doors"}), r.frames(40);
        CHECK(world().extra(door).hasCollision);
    });
}

// A gate that no list has, 5 m wide: one stands at its far end. And one that is told to open.
void gatesOfTheGame() {
    Run r;
    bool isKnown = false;
    r.play([&] {
        World& w = world();
        if (!w.version.rows[static_cast<int>(Fact::DoorPart)].address) return;
        isKnown = true;
        w.setPlace(w.player, {100, 200, World::ground + 1});
        const Handle gate = w.make(4, 0x7777777777777777, {107.5f, 199, World::ground}, 1.5708f, 3), wall = w.make(4, 0x7777777777777778, {100, 203, World::ground}, 0, 3);
        w.gates[0xabc0abc0abc0] = {.thing = gate, .side = -1};
        w.setPlace(w.player, {103.2f, 199, World::ground + 1});
        r.open(), r.to({"Travel", "Walk through doors"}), r.frames(40);
        CHECK(!w.extra(gate).hasCollision && w.extra(wall).hasCollision);
        w.extra(gate).hasCollision = true, r.frames(40); // the game does that
        CHECK(!w.extra(gate).hasCollision);
        w.setPlace(w.player, {80, 199, World::ground + 1}), r.frames(40);
        CHECK(w.extra(gate).hasCollision && w.extra(gate).alpha == 255);
        r.to({"Walk through doors"}), r.to({"Open a door or gate"}), r.frames(5);
        CHECK(r.shows("none within 15 m"));
        w.setPlace(w.player, {100, 199, World::ground + 1}), r.press(cross), r.frames(250);
        CHECK(w.gates[0xabc0abc0abc0].isOpen && !w.gates[0xabc0abc0abc0].isLocked && w.calls[Fact::DoorOpen] == 2);
        r.press(cross), r.frames(5);
        CHECK(r.shows("is open already") && w.calls[Fact::DoorOpen] == 2);
    });
    for (const char* line : {"door: near: 7777777777777777, a door", "door: near: 7777777777777778, no door", "door: was solid again: 7777777777777777"}) CHECK(!isKnown || r.console.logHas(line));
}

// The levels lie where the game's data has them, and the number is as before after they were looked for.
void criminalProfile() {
    Run r;
    r.play([&] {
        World& w = world();
        auto &jason = w.profiles[World::jasonRecord], &lucia = w.profiles[World::luciaRecord];
        jason = {-90, 1}, lucia = {-5, 0};
        r.open(), r.to({"Me", "Criminal profile"}), r.find("Profile"), r.frames(5);
        CHECK(r.shows("Violent") && jason.number == -90);
        const auto spin = [&](uint32_t to) { r.press(to), r.frames(5); };
        spin(right);
        CHECK(r.shows("Psycho") && jason.number == -130 && jason.stage == 1);
        spin(right);
        CHECK(r.shows("Irredeemable") && jason.number == -130 && jason.stage == 3);
        spin(right);
        CHECK(r.shows("Irredeemable") && jason.stage == 3);
        spin(left);
        CHECK(r.shows("Psycho") && jason.stage == 0);
        spin(left), spin(left), spin(left);
        CHECK(r.shows("Professional") && jason.number == 0);
        spin(left);
        CHECK(r.shows("Professional") && jason.number == 0 && jason.stage == 0);
        spin(right);
        CHECK(r.shows("Hardened") && jason.number < -20 && jason.number > -61 && lucia.number == -5);
        // The one without a way back.
        jason = {-150, 3}, r.frames(5);
        CHECK(r.shows("Irredeemable"));
        spin(left);
        CHECK(r.shows("Psycho") && jason.stage == 0 && jason.number == -130);
        spin(left);
        CHECK(r.shows("Violent") && jason.stage == 0 && jason.number > -130 && jason.number <= -61);
        // It never gets worse, but better. For each of the two by themselves.
        r.to({"It never gets worse"}), r.frames(5);
        const float kept = jason.number;
        jason.number -= 30, jason.stage = 3, r.frames(5);
        CHECK(jason.number == kept && jason.stage == 0);
        jason.number = -40, r.frames(5), jason.number = -50, r.frames(5);
        CHECK(jason.number == -40);
        w.character = 0xd058819f, r.frames(5);
        CHECK(lucia.number == -5 && jason.number == -40);
        lucia.number = -25, r.frames(5);
        CHECK(lucia.number == -5);
        r.find("Profile"), spin(right);
        CHECK(r.shows("Hardened") && lucia.number < -20 && jason.number == -40);
        r.to({"It never gets worse"}), lucia.number = -25, r.frames(5);
        CHECK(lucia.number == -25);
        w.character = 0, r.find("Profile"), spin(right);
        CHECK(r.shows("only as Jason or Lucia") && lucia.number == -25 && jason.number == -40);
    });
    CHECK(!r.console.logHas("C1") && !r.console.logHas("C2") && r.console.logHas("profile: kept from getting worse"));
}

// A new profile is told by the game itself: by one of its plain deeds, over the edge of the level and no further than one.
// While it must not get worse, the bad ones do not count, and so nothing of them is shown.
void profileIsTold() {
    Run r;
    bool isKnown = false;
    r.play([&] {
        World& w = world();
        isKnown = w.version.rows[static_cast<uint32_t>(Fact::ProfileData)].address != 0;
        auto& jason = w.profiles[World::jasonRecord];
        r.open(), r.to({"Me", "Criminal profile"}), r.find("Profile"), r.frames(5);
        const auto spin = [&](uint32_t to) { w.told.clear(), r.press(to), r.frames(5), CHECK(w.told.empty()), r.frames(90); };
        const auto wasTold = [&](uint32_t deed, int before, int after, int stage) {
            return isKnown ? w.told.size() == 1 && w.told[0].who == World::jasonRecord && w.told[0].deed == deed && w.told[0].before == before && w.told[0].after == after && w.told[0].stage == stage : w.told.empty();
        };
        constexpr uint32_t bad = 0x105, good = 0x106;
        spin(right), CHECK(wasTold(bad, 7, 5, 0) && r.shows("Hardened"));
        spin(right), CHECK(wasTold(bad, 5, 4, 0) && r.shows("Violent"));
        spin(right), CHECK(wasTold(bad, 4, 2, 0) && r.shows("Psycho"));
        spin(right), CHECK(wasTold(bad, 2, 2, 3) && r.shows("Irredeemable"));
        spin(left), CHECK(wasTold(bad, 4, 2, 0) && r.shows("Psycho") && jason.number == -130);
        spin(left), CHECK(wasTold(good, 2, 4, 0) && r.shows("Violent"));
        spin(left), CHECK(wasTold(good, 4, 5, 0) && r.shows("Hardened"));
        spin(left), CHECK(wasTold(good, 5, 7, 0) && r.shows("Professional") && jason.number == 0);
        spin(left), CHECK(w.told.empty());
        // Several quick ones are told once. There and back again: not at all.
        const auto quick = [&](uint32_t to, int times) { for (int i = 0; i < times; i++) r.press(to), r.frames(5); };
        w.told.clear(), quick(right, 3), r.frames(90), CHECK(wasTold(bad, 4, 2, 0) && r.shows("Psycho") && jason.number == -130);
        w.told.clear(), quick(left, 3), r.frames(90), CHECK(wasTold(good, 5, 7, 0) && r.shows("Professional") && jason.number == 0);
        w.told.clear(), quick(right, 2), quick(left, 2), r.frames(90), CHECK(w.told.empty() && jason.number == 0);
        // Somebody else by then: nothing is told, and nothing of theirs changes.
        const float hers = w.profiles[World::luciaRecord].number;
        const uint32_t him = w.character;
        w.told.clear(), quick(right, 1), w.character = 0xd058819f, r.frames(90), CHECK(w.told.empty() && w.profiles[World::luciaRecord].number == hers);
        w.character = him, r.frames(5), spin(left);
        spin(right);
        const auto before = std::vector<uint8_t>(&w.allDeeds[0][0], &w.allDeeds[0][0] + sizeof w.allDeeds);
        const auto isAsBefore = [&] { return std::equal(before.begin(), before.end(), &w.allDeeds[0][0]); };
        const float number = jason.number;
        r.to({"It never gets worse"}), r.frames(5), w.told.clear();
        if (isKnown) {
            CHECK(!isAsBefore());
            for (const uint32_t deed : {0x101u, 0x102u, 0x103u, 0x104u, 0x105u}) w.doDeed(World::jasonRecord, deed);
            CHECK(w.told.empty() && jason.number == number);
            w.doDeed(World::jasonRecord, good), r.frames(5);
            CHECK(w.told.size() == 1 && jason.number == number + 4);
            w.makeDeeds(), r.frames(90), w.told.clear(), w.doDeed(World::jasonRecord, bad); // loaded anew
            CHECK(w.told.empty());
        }
        r.find("Profile"), spin(right), CHECK(wasTold(bad, 5, 4, 0) && r.shows("Violent")); // by hand it still does
        w.told.clear(), r.frames(5);
        if (isKnown) w.doDeed(World::jasonRecord, bad), CHECK(w.told.empty());
        r.to({"It never gets worse"}), r.frames(5);
        CHECK(isAsBefore());
        if (isKnown) w.doDeed(World::jasonRecord, bad), CHECK(w.told.size() == 1);
        r.to({"It never gets worse"}), r.frames(5);
        CHECK(isAsBefore() != isKnown);
    });
    CHECK(!r.console.logHas("C1") && !r.console.logHas("C2") && r.console.logHas("profile: told with") == isKnown);
}

void droneFlies() {
    for (const bool inCar : {false, true}) {
        Run r;
        r.play([&] {
            const Handle own = inCar ? r.drive() : world().player;
            const int objects = world().count(4);
            r.open(), r.to({"Toys", "Drone", "Drone"}), r.frames(5);
            while (!world().chosenRow().empty()) r.back();
            r.frames(400);
            CHECK(world().extra(own).isFrozen && world().calls[Fact::CamMake] == 1 && world().count(4) == objects + 7);
            const auto eye = [] { const auto& l = world().last[Fact::CamPlace]; V v; std::memcpy(&v, &l[1], 12); return v; };
            CHECK(r.shows("SIGNAL"));
            // Up, and forward over some people.
            world().stick[5] = 255, r.frames(150), world().stick[5] = 0, r.frames(60);
            CHECK(eye().z > World::ground + 15);
            world().stick[1] = 0, r.frames(120), world().stick[1] = 128, r.frames(90);
            const V over = world().place(world().all(4).front());
            CHECK(over.y > 225 && world().place(own).y < 205);
            CHECK(world().seenByGame == 0);
            std::vector<Handle> below;
            for (int i = 0; i < 4; i++) {
                below.push_back(r.traffic(over.x + static_cast<float>(i) - 1.5f, over.y + 1));
                world().sit(world().make(3, 0x3333333333333333, world().place(below.back()), 0, 3), below.back());
            }
            const int booms = world().calls[Fact::Explode];
            r.press(cross), r.frames(200);
            CHECK(world().calls[Fact::Explode] == booms + 1 && world().last[Fact::Explode][2] == 40 && r.shows("HITS"));
            // Something under it comes along, and stays where it is let go.
            r.press(square), r.frames(20), CHECK(r.shows("fly lower to grab"));
            world().stick[4] = 255, r.frames(100), world().stick[4] = 0, r.frames(60);
            r.press(square), r.frames(30);
            world().stick[5] = 255, r.frames(100), world().stick[5] = 0, r.frames(60);
            CHECK(std::ranges::count_if(below, [](Handle h) { return world().place(h).z > World::ground + 8; }) == 1);
            CHECK(world().calls[Fact::GoLimp] == 0); // the vehicle, never whoever sits in it
            r.press(square), r.frames(200);
            CHECK(std::ranges::count_if(below, [](Handle h) { return world().place(h).z > World::ground + 8; }) == 0);
            // It does not leave its range.
            world().stick[1] = 0, world().buttons = l3, r.frames(2500), world().stick[1] = 128, world().buttons = 0, r.frames(30);
            const V farthest = world().place(world().all(4).front());
            CHECK(std::hypot(farthest.x - 100, farthest.y - 200) > 500 && std::hypot(farthest.x - 100, farthest.y - 200) < 640);
            // The menu takes its own buttons, and the drone goes on.
            r.open(), r.to({"Toys", "Drone"}), r.set("It drops", 2), r.press(cross), r.frames(10);
            CHECK(world().extra(own).isFrozen);
            r.find("It drops");
            while (!world().chosenRow().empty()) r.back();
            r.frames(30), CHECK(world().extra(own).isFrozen);
            const int cars = world().count(2);
            world().buttons = cross, r.frames(300), world().buttons = 0, r.frames(300);
            CHECK(world().count(2) > cars && world().calls[Fact::CarExplode] > 0);
            r.press(circle), r.frames(60);
            CHECK(!world().extra(own).isFrozen && world().calls[Fact::CamDestroy] == world().calls[Fact::CamMake] && world().count(4) == objects);
            r.frames(700), CHECK(world().count(2) == cars);
            world().buttons = square, r.frames(3), CHECK(world().seenByGame == square), world().buttons = 0, r.frames(3);
        });
        CHECK(r.kept().moreRecords[0] >= 4);
    }
    {
        Run r;
        r.play([&] {
            r.open(), r.to({"Camera"}), r.set("Camera", -1), r.frames(60), CHECK(r.me().isFrozen), r.back(); // out of free flight
            r.to({"Toys", "Drone"}), r.set("View", 1), r.to({"Blow up in a crash"}), r.back(9), r.frames(30);
            r.go({"Toys", "Drone", "Drone"}), r.back(2), r.back(), r.frames(300);
            CHECK(r.me().isFrozen && world().calls[Fact::EffectOn] == 1);
            world().stick[5] = 255, r.frames(80), world().stick[5] = 0, r.frames(20), world().stick[1] = 0, r.frames(100);
            const int booms = world().calls[Fact::Explode];
            world().stick[1] = 128, world().stick[4] = 255, r.frames(120), world().stick[4] = 0;
            CHECK(world().calls[Fact::Explode] == booms + 1 && world().last[Fact::Explode][2] == 40);
            r.frames(200), CHECK(r.me().isFrozen && world().calls[Fact::CamMake] == 2);
            world().isInScene = true, r.frames(60), world().isInScene = false, r.frames(60);
            CHECK(!r.me().isFrozen && world().calls[Fact::CamDestroy] == 2 && world().count(4) == 0 && world().calls[Fact::EffectOff] == 1);
        });
    }
    // Somebody on foot hangs limp all the way, also when the game lets them get up, and when the call does nothing. Without the
    // game's own drone it is built.
    for (const bool works : {true, false}) {
        Run r;
        world().limpWorks = works, world().noModel = {0x755eadb389142843};
        r.play([&] {
            const Handle man = world().make(3, 0x3333333333333333, {100, 203, World::ground + 1}, 0, 3);
            r.go({"Toys", "Drone", "Drone"}), r.back(2), r.back(), r.frames(100);
            CHECK(world().count(4) == 11);
            world().stick[1] = 90, r.frames(30), world().stick[1] = 128, r.frames(60);
            r.press(square), r.frames(60), CHECK(world().calls[Fact::GoLimp] > 0 && world().extra(man).hasFallen);
            world().stick[5] = 255, r.frames(60);
            world().extra(man).hasFallen = false, r.frames(60), CHECK(world().extra(man).hasFallen);
            world().stick[5] = 0, r.frames(60);
            CHECK(world().place(man).z > World::ground + 10);
            const int limp = world().calls[Fact::GoLimp];
            r.press(square), r.frames(200), CHECK(world().place(man).z < World::ground + 2 && world().calls[Fact::GoLimp] == limp + 1);
        });
        CHECK(r.console.logHas("drone: built"));
    }
    // Taken out in the middle of it: nothing stays.
    Run r;
    r.play([&] {
        r.open(), r.to({"Toys", "Drone", "Drone"}), r.frames(200);
        CHECK(r.me().isFrozen);
    });
    CHECK(!r.me().isFrozen && world().count(4) == 0);
}

void meteorCars() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        r.open();
        r.to({"Toys", "Meteor cars"});
        r.set("How often", 1), r.to({"Meteor cars"});
        std::set<Handle> seen, down;
        float highest = 0, closest = 1e9f;
        int most = 0;
        for (int i = 0; i < 2500; i++) {
            r.frames(1);
            most = std::max(most, world().count(2) - 1);
            for (const Handle h : world().all(2)) {
                if (h == car || !world().extra(h).isBurning) continue;
                seen.insert(h), highest = std::max(highest, world().place(h).z - World::ground);
                if (world().extra(h).isDead && down.insert(h).second) closest = std::min(closest, std::hypot(world().place(h).x - 100, world().place(h).y - 200));
            }
        }
        printf("      meteor cars: %zu came, from %.0f m up, at most %d at once, the nearest came down %.0f m away\n", seen.size(), highest, most, closest);
        CHECK(seen.size() > 15 && highest > 70 && most <= 12 && closest > 13 && world().calls[Fact::CarExplode] > 12);
        r.find("Meteor cars"), r.press(cross), r.frames(400);
        CHECK(world().count(2) == 1);
    });
}

void quickButton() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(15);
        r.press(left), r.press(left), r.frames(60); // it does not switch remembering on by itself
        r.open(), r.to({"World and time", "Rewind"}), CHECK(r.shows("Start remembering"));
        r.to({"Remember"}), r.press(circle, 80), r.frames(60);
        for (int i = 0; i < 200; i++) world().extra(car).velocity = {0, 15, 0}, r.frames(1);
        const float far = world().place(car).y;
        world().buttons = left;
        r.frames(3);
        CHECK(world().seenByGame == left);
        world().buttons = 0;
        r.frames(3);
        world().buttons = left;
        r.frames(3);
        CHECK(world().seenByGame == 0);
        world().buttons = 0;
        r.frames(50);
        CHECK(world().place(car).y < far && world().shownTexts().size() > 0);
    });
}

// ---------------------------------------------------------------- long evenings

// The game closes in the middle of one of our powers: the next time, that one stays off.
void closedDuringAPower() {
    Run r;
    chancla::Saved s = r.kept();
    s.option[6] = 1;
    s.option[24 + 0] = 1; // god mode kept on
    s.option[24 + 4] = s.option[24 + 5] = 100, s.seal();
    std::memcpy(r.disk.data(), &s, sizeof s);
    r.console.at(Run::ready, [&] {
        CHECK(r.me().isInvincible);
        // As it looks when the game dies inside the first power.
        auto& l = r.console.linkForTests(chancla::Image(guest).linkAt());
        l.doing = 1, l.calling = 1 + static_cast<uint32_t>(Fact::SetProofs);
        r.console.runsFrames = false;
        r.console.die();
    });
    r.go();
    CHECK(r.outcome == Outcome::GameClosed && r.console.logHas("C2 closed in power 0 in set_proofs"));
    Run again;
    again.disk = r.disk;
    again.play([&] { CHECK(!again.me().isInvincible && again.console.logHas("left off")); });
    Run third; // only once
    third.disk = again.disk;
    third.play([&] {});
}

// Somebody who presses everything, in a busy street, while the game does what games do.
void monkey(uint32_t seed) {
    std::mt19937 dice(seed);
    const auto roll = [&](int n) { return static_cast<int>(dice() % static_cast<uint32_t>(n)); };
    Run r(static_cast<int>(seed % 3), seed % 4 == 0);
    if (seed % 2) { // half of them in French
        chancla::Saved s;
        std::memcpy(&s, r.disk.data(), sizeof s);
        s.option[19] = 1, s.seal();
        std::memcpy(r.disk.data(), &s, sizeof s);
    }
    r.console.at(Run::ready, [&] {
        world().mayAttackMe = true;
        const Handle jason = world().player;
        r.drive(12);
        for (int i = 0; i < 24; i++) r.traffic(60 + 9.0f * static_cast<float>(i % 10), 150 + 30.0f * static_cast<float>(i / 2), static_cast<float>(roll(15)));
        for (int i = 0; i < 20; i++) world().make(3, 0x4444444444444444, {80 + 3.0f * static_cast<float>(i), 220, World::ground + 1}, 0, 3);
        r.open();
        for (int i = 0; i < 2600 && world().broken.empty(); i++) {
            static constexpr uint32_t keys[] = {up, down, left, right, cross, cross, cross, circle, down, right};
            r.press(keys[roll(10)], roll(12) == 0 ? 40 : 1 + roll(3));
            if (roll(20) == 0) r.open();
            if (world().var<int32_t>(Fact::KeyboardState) == 0) roll(3) ? void(world().typed = "a") : void(world().var<int32_t>(Fact::KeyboardState) = 2);
            if (const Handle car = r.me().car; car.low && world().memory(car)) world().extra(car).velocity.y = static_cast<float>(roll(35));
            switch (roll(60)) {
            case 0: r.me().isDead = true, r.frames(60), r.me().isDead = false; break;                                            // wasted
            case 1: world().isInScene = true, r.frames(40), world().isInScene = false; break;                                     // a scene
            case 2: world().isPaused = true, r.frames(40), world().isPaused = false; break;                                       // the pause menu
            case 3:                                                                                                               // loading, with another body afterwards
                world().var<int32_t>(Fact::Loading) = 2, world().isPlaying = false, r.frames(50), world().var<int32_t>(Fact::Loading) = 0, world().isPlaying = true;
                break;
            case 4: world().sit(world().player, {}); break;                                                                       // gets out
            case 5:                                                                                                               // gets into another one
                if (const auto cars = world().all(2); !cars.empty()) world().sit(world().player, cars[static_cast<size_t>(roll(static_cast<int>(cars.size())))]);
                break;
            case 6:                                                                                                               // the street goes on: some leave, some come
                for (const Handle h : world().all(2))
                    if (roll(6) == 0 && !(world().extra(h).isKept) && !(h == r.me().car)) world().destroy(h);
                for (int k = 0; k < 4 && world().count(2) < 60; k++) r.traffic(60 + static_cast<float>(roll(100)), world().place(world().player).y + static_cast<float>(roll(120)), 8);
                break;
            case 7: // even what was kept can go, with a mission
                for (const Handle h : world().all(2 + roll(3)))
                    if (roll(4) == 0 && !(h == r.me().car) && !(h == world().player) && !(h == jason) && !(h == world().lucia)) world().destroy(h);
                break;
            case 8: if (world().player == jason) world().player = world().lucia; else if (world().player == world().lucia) world().player = jason; break;
            case 13: world().var<uint8_t>(Fact::Mission) ^= 1; break;                                                             // a mission starts or ends
            case 9: world().running = world().running ? 0 : 4; break;
            case 10: world().stars = roll(7); break;
            case 11: world().tellsJumps = roll(2), r.me().flags[-2] = roll(2), world().starsAllowed = roll(6), world().rampsHaveNoShape = roll(2), world().fleeingWorks = roll(2), world().starsForbidden = roll(8) == 0; break;
            case 12: world().newHud(); r.frames(5); break; // a save is loaded: everything in the old one is gone
            default: break;
            }
        }
        world().isPlaying = true, world().running = 0;
        r.console.leaveAsked = true;
    });
    r.go();
    if (!CHECK(r.outcome == Outcome::Left && r.rulesKept() && isUntouched())) printf("    seed %u, outcome %d\n", seed, static_cast<int>(r.outcome));
    for (const Handle h : world().all(2)) CHECK(!world().extra(h).isFrozen);
    if (!CHECK(world().count(4) == 0)) {
        for (const Handle h : world().all(4)) printf("    left: model %llx at %.0f %.0f %.0f, attached to %u\n", static_cast<unsigned long long>(world().modelOf(h)), world().place(h).x, world().place(h).y, world().place(h).z, world().extra(h).attachedTo.low);
    }
    CHECK(world().gameSpeed == 1);
}

// Forty minutes in the street with some of it always on, and a look into the menu every now and then.
void longSession() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(14);
        r.open();
        r.to({"Me", "God mode"}), r.back();
        r.to({"My vehicle", "Vehicle god mode"}), r.back();
        r.to({"World and time", "Rewind", "Remember"}), r.back(2);
        r.to({"Toys", "Part the traffic"}), r.to({"Ramp car", "Ramp car"});
        r.press(circle, 80), r.frames(60);
        std::mt19937 dice(7);
        for (int second = 0; second < 2400; second++) {
            world().extra(car).velocity = {0, 14, 0};
            if (second % 3 == 0) {
                for (const Handle h : world().all(2))
                    if (!(h == car) && std::abs(world().place(h).y - world().place(car).y) > 130) world().destroy(h);
                if (world().count(2) < 30) r.traffic(96 + static_cast<float>(dice() % 9), world().place(car).y + 90, 5);
            }
            if (world().place(car).y > 20000) world().setPlace(car, {100, 0, World::ground + 0.6f}); // round again
            if (second % 60 == 59) r.open(), r.press(down), r.press(down), r.press(circle, 60);
            r.frames(62);
        }
        CHECK(r.me().isInvincible && world().extra(car).isInvincible && world().count(4) == 1);
    });
    CHECK(r.console.lines.size() < 400);
}

// Pictures of the real drawing, for people.
void pictures() {
    const auto save = [](const char* name) { std::ofstream(std::string("build/pictures/") + name + ".svg") << world().svg("<use href='#scene'/>"); };
    const auto down_ = [](Run& r, int n) { while (n--) r.press(down), r.frames(6); };
    const auto along = [](Run& r, int n) { while (n--) r.press(right), r.frames(6); };
    {
        Run r(Run::deck);
        r.play([&] {
            const Handle car = r.drive(20);
            r.open(), r.frames(30);
            save("deck-start");
            r.press(cross), r.frames(30), r.press(cross), r.frames(30), r.press(cross), r.frames(90); // Toys, Ramp car, on
            along(r, 1);
            for (int i = 0; i < 90; i++) world().extra(car).velocity.y = 30, r.frames(1);
            for (int i = 0; i < 5; i++) r.traffic(100, world().place(car).y + 20 + 20 * static_cast<float>(i), 6);
            for (int i = 0; i < 140; i++) world().extra(car).velocity.y = 30, r.frames(1);
            save("deck-ramp-car");
            r.back(2), along(r, 1), r.press(cross), r.frames(25);
            r.press(cross), along(r, 2);
            for (int i = 0; i < 6; i++) r.press(up);
            r.frames(60);
            save("deck-me");
            r.back(), along(r, 1), r.press(cross), r.frames(20), r.press(cross), r.frames(20), along(r, 9), r.press(cross), r.frames(20), along(r, 6);
            r.press(cross, 45), along(r, 1), r.frames(60);
            save("deck-vehicles");
        });
    }
    {
        Run r(Run::list);
        r.play([&] {
            r.drive(20);
            r.open(), down_(r, 1), r.press(cross), r.frames(25), r.press(cross), down_(r, 2);
            for (int i = 0; i < 6; i++) r.press(right);
            r.frames(200);
            save("list-me");
            for (int i = 0; i < 20 && !r.shows("Type what you look for"); i++) r.press(up, 2), r.frames(20);
            save("list-search-bar"), world().typed = "car", r.press(cross), r.frames(60), save("list-found"), r.press(right, 2), r.back(9), r.frames(30);
            world().buttons = r1, r.frames(3), world().buttons = r1 | down, r.frames(40), world().stick[2] = 255, r.frames(20), save("wheel");
            world().stick[2] = 128, r.frames(30), world().buttons = 0, r.frames(20);
        });
    }
    {
        Run r;
        r.play([&] {
            r.drive(20);
            r.open();
            r.to({"Spawn a vehicle", "By class", "Sports"});
            down_(r, 2), r.frames(60);
            save("panel-vehicles");
            r.back(3), r.frames(30), save("panel-main");
            r.go({"Toys"}), r.back(), r.press(up), r.frames(30), save("panel-search-bar"), r.press(down), r.frames(20);
            r.go({"Toys", "Ramp car", "Ramp car"}), r.find("Angle"), r.frames(60), save("panel-ramp-car"), r.press(up), r.press(up), r.press(cross), r.frames(20);
            r.go({"Toys", "Drone"}), r.find("It drops"), r.frames(60), save("panel-drone"), r.back(2);
            r.go({"People", "Your people"}), r.find("Come here"), r.frames(60), save("panel-people");
            r.go({"Chaos"}), r.frames(40), save("panel-chaos"), r.back(), r.to({"World and time"}), r.frames(40), save("panel-world"), r.back();
            r.to({"Me", "God mode"}), r.set("Wanted level", 6), r.frames(200);
            save("panel-me");
            r.set("Wanted level", -6), r.frames(120), r.back();
            world().starsForbidden = true;
            r.to({"Me"}), r.set("Wanted level", 2), r.frames(260);
            save("panel-problem");
        });
    }
    {
        Run r(Run::deck, true);
        r.play([&] {
            r.drive(20);
            r.open(), r.press(up), r.frames(60);
            save("deck-pad-only");
        });
    }
    for (const char* n : {"deck-start", "deck-ramp-car", "deck-me", "deck-vehicles", "list-me", "panel-me", "panel-vehicles", "panel-problem", "deck-pad-only"})
        CHECK(std::ifstream(std::string("build/pictures/") + n + ".svg").good());
}

// ---------------------------------------------------------------- since 1.1.0

// The tables of a processor, with one page of data, one of code that can only be run, and one that can only be read.
constexpr uint64_t direct = 0xffff800000000000;
void pageTables() {
    struct Memory final : chancla::KernelMemory {
        std::map<uint64_t, uint64_t> word;
        std::set<uint64_t> deadly; // pages that take the console down
        int touched = 0;
        bool read(uint64_t at, void* to, size_t size) override {
            touched += deadly.contains((at - direct) & ~0xfffull);
            const auto w = word.find(at - direct);
            if (size != 8 || w == word.end()) return false;
            return std::memcpy(to, &w->second, 8), true;
        }
        bool write(uint64_t at, const void* from, size_t size) override {
            touched += deadly.contains((at - direct) & ~0xfffull);
            return size == 8 && (std::memcpy(&word[at - direct], from, 8), true);
        }
        void map(uint64_t table, uint64_t at, uint64_t physical, uint64_t marks, uint64_t free) {
            for (int level = 39; level > 12; level -= 9) {
                uint64_t& e = word[table + (at >> level & 511) * 8];
                if (!e) e = (free + static_cast<uint64_t>(level) * 0x1000) | 7;
                table = e & 0x000ffffffffff000;
            }
            word[table + (at >> 12 & 511) * 8] = physical | marks;
        }
    } m;
    constexpr uint64_t own = 0x1000, other = 0x2000, data = 0x700000, code = 0x701000, constant = 0x702000, never = 1ull << 63, onlyRuns = 1ull << 58;
    // The kernel's part: everything in one piece, with large pages.
    const uint64_t d = direct;
    m.word[own + (d >> 39 & 511) * 8] = 0x3000 | 3, m.word[0x3000 + (d >> 30 & 511) * 8] = 0x4000 | 3;
    for (uint64_t i = 0; i < 8; i++) m.word[0x4000 + ((d >> 21 & 511) + i) * 8] = i << 21 | 3 | 1 << 7 | never;
    m.map(other, 0x10000000, data, 7 | never, 0x100000), m.map(other, 0x10001000, code, 5 | onlyRuns, 0x100000), m.map(other, 0x10002000, constant, 5 | never, 0x100000);
    m.map(other, 0x10003000, 0x703000, 7, 0x100000);
    m.word[data + 0x18] = 111, m.word[code] = 222, m.word[constant] = 333, m.word[0x703000] = 444;
    m.deadly = {code};
    const chancla::PageWriter writer(m, d, own, other);
    const auto says = [&](uint64_t at, uint64_t before, uint64_t after) { const char* const why = writer.write(at, before, after); return std::string(why ? why : "good"); };
    CHECK(says(0x10000018, 111, 112) == "good" && m.word[data + 0x18] == 112);
    CHECK(says(0x10000018, 111, 113) == "something else is there" && m.word[data + 0x18] == 112);
    CHECK(says(0x10001000, 222, 1) == "not data" && says(0x10002000, 333, 1) == "not data" && says(0x10003000, 444, 1) == "not data");
    CHECK(says(0x10009000, 0, 1) == "nothing there" && says(0x5000000000, 0, 1) == "nothing there" && says(0x1000001c, 0, 1) == "not a multiple of 8");
    CHECK(m.touched == 0 && m.word[code] == 222 && m.word[constant] == 333 && m.word[0x703000] == 444);
}

// An official copy on some firmwares: its code runs, but shows itself to nobody.
void hiddenCode() {
    {
        Run r;
        r.console.isHidden = true;
        r.play([&] {
            CHECK(r.console.logHas("its code is hidden") && r.console.logHas("with kstuff, as the code is hidden") && r.console.logHas("may run, and nothing else"));
            CHECK(callBytes() == places[3] && roomIsEmpty() && world().var<uint64_t>(Fact::ScriptSlot) != places[0]);
            CHECK(r.console.noticeHas("official copy") && r.console.toldHidden);
            r.open(), r.to({"Me", "God mode"}), r.frames(10);
            CHECK(r.me().isInvincible);
        }, 16000);
    }
    {
        Run r; // without kstuff nothing is written
        r.console.isHidden = true, r.console.kstuff = false;
        r.go();
        CHECK(r.outcome == Outcome::NotPlaced && r.isClean() && r.console.writes == 0 && r.console.noticeHas("needs kstuff"));
    }
    {
        Run r; // and it may come later
        r.console.isHidden = true, r.console.kstuff = false;
        r.console.at(8000, [&] { r.console.kstuff = true; });
        r.play([&] { CHECK(world().var<uint64_t>(Fact::ScriptSlot) != places[0]); }, 20000);
    }
    {
        Run r;
        r.console.isHidden = true, r.console.runAllowed = false;
        r.go();
        CHECK(r.outcome == Outcome::NotPlaced && r.isClean() && r.console.writes == 0);
    }
    for (int operation = 0; operation < 400; operation += 7)
        for (const auto fault : {SimConsole::Fault::Refuse, SimConsole::Fault::GameDies}) {
            Run r;
            r.console.isHidden = true, r.console.breakAt(operation, fault);
            r.console.at(25000, [&] { r.console.leaveAsked = true; });
            r.go();
            if (!CHECK(r.rulesKept() && r.console.writesWhenDead == 0 && (r.console.isDead || isUntouched()))) return void(printf("    at operation %d\n", operation));
        }
}

void searchBar() {
    for (const int look : {Run::panel, Run::list, Run::deck}) {
        Run r(look);
        r.play([&] {
            const bool isDeck = look == Run::deck, isPanel = look == Run::panel;
            r.open();
            const auto type = [&](const char* text) {
                r.press(isDeck ? left : up), r.frames(10);
                CHECK(r.shows("Type what you look for"));
                if (isPanel) CHECK(world().chosenRow() == "Search the whole menu");
                world().typed = text, r.press(cross), r.frames(40);
            };
            type("snake");
            CHECK(r.shows("snake") || r.shows("SNAKE"));
            r.press(cross), r.frames(5); // the first one that was found
            CHECK(r.shows("Snake") || r.shows("SNAKE"));
            if (!isPanel) return;
            CHECK(world().chosenRow() == "Snake"), CHECK(r.shows("Toys: Quick wheel. "));
            r.press(cross), r.back();
            CHECK(world().chosenRow() == "Toys"); // back where it began
            // A page, a value, and a list in which there is something.
            type("slow motion");
            r.find("Slow motion"), r.press(down, 2), r.find("Slow motion"); // of the ramp car, and of the whole game
            r.press(left, 2), r.frames(20);
            CHECK(r.shows("95 %"));
            r.press(right, 2), r.back();
            type("dominator");
            CHECK(r.find("Spawn a vehicle")), r.press(cross), r.frames(25);
            CHECK(world().chosenRow().find("Dominator") != std::string::npos);
            r.press(cross), r.frames(90);
            CHECK(world().count(2) == 1);
            r.back(2);
            CHECK(world().chosenRow() == "Toys");
            // Only the main menu has it. On a page, up from the first row is the last one.
            r.to({"Chaos", "Fun"}), r.find("Fireworks"), r.press(up, 2), r.frames(20);
            CHECK(world().chosenRow() == "Drunk" && !r.shows("Search the whole menu"));
            r.press(down, 2), r.frames(20), CHECK(world().chosenRow() == "Fireworks"), r.back(2), r.find("Toys");
            r.press(up, 2), r.press(up, 2), r.frames(20), CHECK(world().chosenRow() == "Settings"); // on over it to the last row
            r.press(down, 2), r.frames(20), type("tornado");
            CHECK(r.find("Tornado")), r.press(cross), r.frames(25);
            CHECK(r.shows("Where it goes"));
            r.back(2);
            CHECK(r.shows("Toys") && r.shows("Chaos"));
            type("qqqq");
            CHECK(r.shows("Nothing found for") && world().chosenRow() == "Search the whole menu"); // for another try
            r.press(down, 2), r.frames(20), CHECK(world().chosenRow() == "Toys");
            for (int i = 0; i < 12; i++) type(i % 2 ? "car" : "time"), r.back();
            CHECK(world().chosenRow() == "Toys");
        });
    }
    Run r; // in French, with and without the accents
    chancla::Saved s;
    std::memcpy(&s, r.disk.data(), sizeof s);
    s.option[19] = 1, s.seal(), std::memcpy(r.disk.data(), &s, sizeof s);
    r.play([&] {
        r.open(), r.press(up), r.frames(10);
        world().typed = "heros", r.press(cross), r.frames(40);
        CHECK(r.shows("Kits de h\xc3\xa9ros"));
    });
}

void quickWheel() {
    for (const int how : {0, 1}) {
        Run r(Run::panel, false);
        chancla::Saved s;
        std::memcpy(&s, r.disk.data(), sizeof s);
        s.option[18] = how, s.seal(), std::memcpy(r.disk.data(), &s, sizeof s);
        r.play([&] {
            const uint32_t with = how == 0 ? r1 : 0;
            const auto choose = [&](uint8_t x, uint8_t y, int held = 40) {
                if (how == 0) world().buttons = r1, r.frames(3);
                else r.press(down);
                world().buttons = with | down, r.frames(held);
                world().stick[2] = x, world().stick[3] = y, r.frames(10);
                CHECK(world().seenStick[2] == 128 && world().seenStick[3] == 128 && !(world().seenByGame & down));
                world().stick[0] = 255, r.frames(2), CHECK(world().seenStick[0] == 255), world().stick[0] = 128; // one can still drive
                const bool isShown = r.shows("God mode") && r.shows("Time stop");
                world().buttons = with, r.frames(2), world().stick[2] = world().stick[3] = 128, world().buttons = 0, r.frames(20);
                return isShown;
            };
            CHECK(choose(128, 0) && r.me().isInvincible); // up: God mode
            CHECK(world().chosenRow().empty()); // and no menu
            CHECK(choose(128, 0) && !r.me().isInvincible);
            CHECK(choose(255, 128) && r.shows("TIME STANDS STILL"));
            CHECK(choose(255, 128)), r.frames(500);
            CHECK(choose(128, 128) && !r.me().isInvincible && r.shownNothing()); // the middle: nothing
            r.open(), CHECK(r.shows("/ 12")); // a short press is the menu, as before
            // Emptied, and filled with something else.
            r.to({"Settings", "Buttons", "Quick wheel", "Top"});
            CHECK(r.shows("free"));
            r.go({"Me"}), r.find("Heal");
            for (int i = 0; i < 4; i++) r.press(cross, 60), r.frames(20); // over the three quick buttons to the wheel
            CHECK(r.shows("Quick wheel"));
            r.back(2), r.frames(20);
            const int before = world().calls[Fact::SetHealth];
            CHECK(!choose(128, 0) && world().calls[Fact::SetHealth] == before + 1);
            r.open(), r.to({"Settings", "Buttons", "Quick wheel", "Quick wheel"}), r.back(4), r.frames(20);
            if (how == 0) world().buttons = r1, r.frames(3), world().buttons = r1 | down, r.frames(6), CHECK(r.shows("/ 12")), world().buttons = 0, r.frames(20); // off: at once
        });
        CHECK(r.kept().isWheelOff == 1 && r.kept().isWheelSet == 1 && r.kept().wheel[0] == quickNumber("Me", "Heal"));
    }
}

float lengthOf(Handle h, int axis = 2) {
    float v[3];
    std::memcpy(v, world().memory(h) + 0x40 + 0x10 * axis, sizeof v);
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}
void giantAndTiny() {
    Run r;
    r.play([&] {
        const Handle car = r.traffic(110, 210), person = world().make(3, 0x3333333333333333, {104, 206, World::ground + 1}, 0, 2);
        r.open(), r.to({"Toys", "Giant and tiny"});
        r.set("Me", 4), r.frames(4);
        CHECK(std::abs(lengthOf(world().player) - 2) < 0.01f && std::abs(lengthOf(car) - 1) < 0.01f && std::abs(lengthOf(person) - 1) < 0.01f);
        r.set("Everybody else", -2), r.set("Other vehicles", 8), r.frames(4);
        CHECK(std::abs(lengthOf(person, 0) - 0.5f) < 0.01f && std::abs(lengthOf(car, 1) - 3) < 0.01f);
        r.frames(400);
        CHECK(std::abs(world().place(world().player).x) < 1000 && std::abs(lengthOf(world().player) - 2) < 0.01f);
        r.set("Me", -4), r.set("Everybody else", 2), r.frames(4);
        CHECK(std::abs(lengthOf(world().player) - 1) < 0.01f && std::abs(lengthOf(person) - 1) < 0.01f && std::abs(lengthOf(car) - 3) < 0.01f);
        r.go({"Settings", "Turn everything off"}), r.press(cross), r.frames(10);
        CHECK(std::abs(lengthOf(car) - 1) < 0.01f);
        r.go({"Toys", "Giant and tiny"}), r.set("Me", 4), r.frames(4);
    });
    CHECK(std::abs(lengthOf(world().player) - 1) < 0.01f); // nobody stays a giant when the menu leaves
}

void throughPortals() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        r.open(), r.to({"Toys", "Portals"});
        lookTo(0, 1, 0), r.to({"Pink portal here"}), r.frames(60);
        CHECK(r.shows("now the other one") && world().count(4) == 8);
        lookTo(1, 0, 0), r.to({"Blue portal here"}), r.frames(60);
        CHECK(world().count(4) == 16);
        // On foot into the first one, which stands 9 m ahead.
        const auto walkInto = [&](V at, V speed) {
            world().setPlace(world().player, at), r.me().velocity = speed;
            for (int i = 0; i < 20; i++) r.frames(1);
            return world().place(world().player);
        };
        V now = walkInto({100, 207.4f, World::ground + 1}, {0, 5, 0});
        CHECK(std::abs(now.x - 107) < 2.5f && std::abs(now.y - 200) < 1.5f && r.me().velocity.x < -2);
        r.frames(60);
        // Another one that comes along.
        const Handle other = world().make(3, 0x3333333333333333, {100.2f, 208.2f, World::ground + 1}, 0, 2);
        world().extra(other).velocity = {0, 3, 0};
        r.frames(12);
        CHECK(std::abs(world().place(other).y - 200) < 2);
        // Larger ones, for vehicles.
        r.set("Size", 1);
        world().setPlace(world().player, {300, 300, World::ground + 1}), r.me().velocity = {};
        lookTo(0, 1, 0), r.to({"Pink portal here"}), lookTo(1, 0, 0), r.to({"Blue portal here"}), r.frames(60);
        CHECK(world().count(4) == 16);
        const Handle car = r.drive(20, {300, 300, World::ground + 0.6f});
        r.frames(45);
        CHECK(world().place(car).x > 295 && world().extra(car).velocity.x < -10 && world().calls[Fact::SetRotation] > 0);
        r.to({"Delete"}), r.frames(20);
        CHECK(world().count(4) == 0);
        // With the gun, one after the other.
        world().setPlace(car, {500, 500, World::ground + 0.6f}), world().sit(world().player, {}), world().setPlace(world().player, {400, 300, World::ground + 1});
        r.to({"Portal gun"}), lookTo(0, 1, -0.3f);
        const int before = world().calls[Fact::IsShooting];
        r.frames(5), CHECK(world().calls[Fact::IsShooting] > before);
        r.to({"Pink portal here"}), r.frames(30);
        CHECK(world().count(4) == 8);
    });
    CHECK(world().count(4) == 0);
}

void disasters() {
    Run r;
    r.play([&] {
        world().mayAttackMe = true;
        world().setPlace(world().player, {100, 200, World::ground + 1});
        std::vector<Handle> cars;
        for (int i = 0; i < 6; i++) cars.push_back(r.traffic(110 + 6.0f * static_cast<float>(i), 210));
        r.open(), r.to({"Chaos"});
        r.set("Earthquake", 2), r.frames(120);
        CHECK(std::any_of(cars.begin(), cars.end(), [&](Handle h) { return world().pushed.contains(h); }) && world().calls[Fact::CamShake] > 3);
        r.set("Earthquake", -2), r.frames(60);
        CHECK(world().last[Fact::CityLightsOff].empty() || !(world().last[Fact::CityLightsOff][0] & 1));
        world().pushed.clear();
        r.to({"Hurricane"}), r.frames(400);
        CHECK(world().calls[Fact::WeatherSet] == 1 && world().calls[Fact::Wind] > 0 && !world().pushed.empty());
        r.to({"Hurricane"}), r.frames(200);
        CHECK(world().calls[Fact::WeatherFree] == 1);
        for (int i = 0; i < 3; i++) r.traffic(world().place(world().player).x + 12, world().place(world().player).y + 8.0f * static_cast<float>(i));
        r.to({"Purge night"}), r.frames(200);
        CHECK(world().calls[Fact::CarAlarm] > 0), CHECK(world().calls[Fact::CityLightsOff] > 0);
        r.frames(1600);
        CHECK(world().calls[Fact::PersonMake] > 0 || world().count(3) > 1), r.to({"Purge night"}), r.frames(200);
        r.go({"Me"}), r.find("Never wanted");
        CHECK(world().calls[Fact::ClockSet] == 1);
    });
}

// Everything that can happen happens, and in the end nothing of it is left.
void chaosMode() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        for (int i = 0; i < 6; i++) r.traffic(110 + 6.0f * static_cast<float>(i), 210);
        r.open(), r.to({"Chaos"}), r.set("How often", -1), r.to({"Chaos mode"});
        for (int minute = 0; minute < 6; minute++) {
            if (minute == 3) r.drive();
            r.frames(3700);
        }
        r.find("Chaos mode"), r.press(cross), r.frames(200);
        CHECK(world().gameSpeed == 1 && std::abs(lengthOf(world().player) - 1) < 0.01f);
    });
    int kinds = 0;
    std::set<std::string> seen;
    for (const std::string& l : r.console.lines)
        if (const size_t at = l.find("chaos mode: "); at != std::string::npos) kinds++, seen.insert(l.substr(at));
    CHECK(kinds > 25 && seen.size() > 12);
}

void heroSets() {
    Run r;
    r.play([&] {
        r.open(), r.to({"Me", "Superpowers", "Hero sets"});
        r.to({"The brute"}), r.frames(10);
        CHECK(r.me().isInvincible && lengthOf(world().player) > 1.7f && r.shows("On"));
        r.to({"The flea"}), r.frames(10);
        CHECK(!r.me().isInvincible && std::abs(lengthOf(world().player) - 0.4f) < 0.01f); // the one before is off
        r.to({"The flea"}), r.frames(10);
        CHECK(std::abs(lengthOf(world().player) - 1) < 0.01f && !r.shows("On"));
        // What was on already stays on.
        r.go({"Me", "God mode"}), r.go({"Me", "Superpowers", "Hero sets", "The ghost"}), r.to({"The ghost"}), r.frames(10);
        CHECK(r.me().isInvincible);
    });
}

// ---- updates. The internet is pretended here; the real way to it has tests of its own, test-update.sh.
using chancla::Fetched, chancla::Trouble, chancla::Number;

struct NoteOnDisk { // as host/update.h has it
    uint64_t magic = 0x3430305457454e43;
    char version[16] = {}, from[16] = {};
    std::array<uint8_t, 32> sum = {};
    uint32_t starts = 0, isGood = 0, done = 0, origin = 0;
    char path[256] = {};
};

std::vector<uint8_t> program(uint8_t what = 1, size_t size = 300000) {
    std::vector<uint8_t> file(size, what);
    static constexpr uint8_t start[20] = {0x7f, 'E', 'L', 'F', 2, 1, 1, 9, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 62, 0};
    std::memcpy(file.data(), start, sizeof start);
    const uint64_t sections = size - 640;
    const uint16_t each = 64, count = 10;
    std::memcpy(&file[40], &sections, 8), std::memcpy(&file[58], &each, 2), std::memcpy(&file[60], &count, 2);
    return file;
}
std::array<uint8_t, 32> sumOf(const std::vector<uint8_t>& file) {
    uint8_t out[32];
    chancla::Sha256 of;
    of.add(file.data(), file.size()), of.end(out);
    std::array<uint8_t, 32> sum;
    std::copy_n(out, 32, sum.begin());
    return sum;
}
std::string listOf(const std::string& version, const std::vector<uint8_t>& file, const std::string& url = "") {
    std::string sum;
    for (const uint8_t b : sumOf(file)) { char two[3]; snprintf(two, sizeof two, "%02x", b), sum += two; }
    const std::string at = url.empty() ? "https://github.com/Brackyt/chancla/releases/download/" + version + "/Chancla.elf" : url;
    return "{\n \"name\": \"Chancla\", \"payloads\": [ {\"id\": \"chancla-leave\", \"url\": \"https://x/\", \"version\": \"v9.9.9\", \"n\": [1, -2.5e3, true, null, {}, []]},\n  {\"id\": \"chancla\", \"filename\": \"Chancla_1.elf\", \"url\": \"" + at +
           "\", \"description\": \"a \\\"b\\\" \\u00e9\", \"version\": \"" + version + "\", \"checksum\": \"" + sum + "\"}]}\n";
}
Fetched bytes(const std::string& text) { return {Trouble::None, "pretended", {text.begin(), text.end()}}; }

// A pretended GitHub with one release.
void release(SimConsole& c, const std::string& version, const std::vector<uint8_t>& file, Fetched answer = {Trouble::None, "the file", {}}) {
    if (answer.trouble == Trouble::None && answer.body.empty()) answer.body = file;
    c.internet = [=](const chancla::Wanted& w) { return w.url.ends_with("/main/payloads.json") ? bytes(listOf(version, file)) : answer; };
}
std::optional<NoteOnDisk> noteOf(const SimConsole& c) {
    const auto at = c.files.find("update.note");
    NoteOnDisk n;
    if (at == c.files.end() || at->second.size() != sizeof n) return std::nullopt;
    std::memcpy(&n, at->second.data(), sizeof n);
    return n;
}
void keep(SimConsole& c, const std::string& version, const std::vector<uint8_t>& file, uint32_t starts, bool isGood) {
    NoteOnDisk n;
    snprintf(n.version, sizeof n.version, "%s", version.c_str());
    n.sum = sumOf(file), n.starts = starts, n.isGood = isGood;
    c.writeFile("update.note", &n, sizeof n), c.writeFile("Chancla.elf", file.data(), file.size());
}

constexpr uint64_t looked = Run::ready + 8000; // the look at the start is over

void versionNumbers() {
    const auto n = [](const char* text) { return Number::of(text); };
    const char* const rising[] = {"0.9.9", "1.0.9 test 1", "1.1.0 test 2", "v1.1.0", "1.2.0 test 2", "1.2.0 test 10", "1.2.0", "1.2.1 test 1", "v1.2.1", "1.10.0", "2.0.0"};
    for (size_t i = 0; i + 1 < std::size(rising); i++) CHECK(n(rising[i]) && n(rising[i]) < n(rising[i + 1]));
    CHECK(n("v1.2.0") == n("1.2.0"));
    for (const char* bad : {"", "b23", "1.2", "1.2.", "1.2.0.1", "1.2.0 test", "1.2.0 test x", "1.2.0 test 1 ", "1.2.0-beta", "vv1.2.0", "1..0", "-1.2.0", "99999999999.1.1", "1.2.0 TEST 1"}) CHECK(!n(bad));
    CHECK(n(chancla::buildName));

    const auto file = program();
    const std::string good = listOf("v9.0.0", file);
    const auto r = chancla::readList(good);
    CHECK(r && r->version == "9.0.0" && r->url == "https://github.com/Brackyt/chancla/releases/download/v9.0.0/Chancla.elf" && r->sum == sumOf(file));
    for (size_t i = 0; i < good.size() - 2; i++) CHECK(!chancla::readList(good.substr(0, i))); // broke off anywhere
    const auto with = [&](const std::string& what, const std::string& now) { std::string s = good; const size_t at = s.find(what); if (at == std::string::npos) CHECK(false); else s.replace(at, what.size(), now); return chancla::readList(s); };
    CHECK(!with("\"id\": \"chancla\"", "\"id\": \"other\"") && !with("\"version\": \"v9.0.0\"", "\"version\": \"new\"") && !with("\"version\": \"v9.0.0\"", "\"version\": 7"));
    CHECK(!with("\"checksum\": \"", "\"checksum\": \"0") && !with("\"checksum\": \"", "\"other\": \"") && !with("{\n", "[\n") && !with("}]}", "}]}}"));
    for (const char* url : {"http://github.com/Brackyt/chancla/releases/download/v9.0.0/Chancla.elf", "https://github.com/Somebody/chancla/releases/download/v9.0.0/Chancla.elf", "https://github.com.evil.test/Brackyt/chancla/releases/download/x",
                            "https://github.com/Brackyt/chancla/releases/download/../../../x/y", "https://github.com/Brackyt/chancla/releases/download/a b"}) CHECK(!chancla::readList(listOf("v9.0.0", file, url)));
    CHECK(!chancla::readList("") && !chancla::readList("<html>login</html>") && !chancla::readList("{}") && !chancla::readList("[]") && !chancla::readList(std::string(5000, '[')) && !chancla::readList(std::string("{\0}", 3)));
    std::mt19937 random(5);
    for (int i = 0; i < 3000; i++) { // any nonsense is read without harm
        std::string s = good;
        for (int k = 0; k < 4; k++) s[random() % s.size()] = static_cast<char>(random());
        (void)chancla::readList(s);
    }
    CHECK(chancla::readList(good).has_value());
}

// Told at the start, one press, and the new one takes its place.
void updating() {
    Run r;
    const auto file = program();
    release(r.console, "v9.0.0", file), r.console.internetTakes = 3000;
    r.console.at(looked - 2000, [&] { r.console.internetTakes = 9000; });
    std::vector<uint8_t> given;
    r.console.loader = [&](const std::vector<uint8_t>& f) { return given = f, r.console.at(r.console.now + 900, [&] { r.console.leaveAsked = true; }), Fetched{Trouble::None, "it took the file", {}}; };
    r.console.at(Run::ready, [&] { CHECK(r.console.noticeHas("Ready") && r.console.wanted.empty()); }); // nothing waits for the internet
    r.console.at(looked, [&] {
        CHECK(r.console.wanted.size() == 1 && r.console.wanted[0].most <= 64 << 10 && !r.console.wanted[0].mayMove);
        r.frames(60), CHECK(r.shows("NEW VERSION OF CHANCLA") && r.shows(chancla::buildName) && r.shows("9.0.0") && r.shows("HOLD D-PAD RIGHT: UPDATE")), CHECK(r.console.files.empty());
        r.press(right, 12), r.frames(10); // a short press is not a yes
        CHECK(r.shows("HOLD D-PAD RIGHT: UPDATE"));
        r.press(right, 50), r.frames(5);
        CHECK(r.shows("Loading. Stay in the game") && !r.shows("HOLD D-PAD RIGHT: UPDATE"));
    });
    r.console.at(looked + 6000, [&] { r.frames(2), CHECK(r.console.wanted.size() == 2 && r.console.wanted[1].url.ends_with("/v9.0.0/Chancla.elf") && r.console.wanted[1].mayMove && r.shows("Loading")); });
    r.go();
    CHECK(r.outcome == Outcome::Left && r.isClean() && given == file);
    const auto note = noteOf(r.console);
    CHECK(note && note->starts == 1 && !note->isGood && std::string(note->version) == "9.0.0" && r.console.files["Chancla.elf"] == file);
    CHECK(r.console.logHas("the newest is 9.0.0"));
}

// The popup only has its own buttons, asks once, and is never in the way.
void updatePopup() {
    const auto file = program();
    const auto start = [&](Run& r) { release(r.console, "v9.0.0", file); };
    const auto shows = [](Run& r) { return r.shows("NEW VERSION OF CHANCLA"); };
    { // Whoever runs and fights goes on with it, and has not said yes.
        Run r;
        start(r);
        r.play([&] {
            r.frames(60), CHECK(shows(r));
            for (const uint32_t button : {cross, circle, square, up, down}) world().buttons = button, r.frames(60), CHECK(world().seenByGame == button), world().buttons = 0, r.frames(3);
            world().buttons = r1 | right, r.frames(60), world().buttons = 0, r.frames(3); // a quick button
            CHECK(shows(r) && r.console.wanted.size() == 1);
            world().buttons = left, r.frames(3), CHECK(!(world().seenByGame & left));
            r.frames(3), world().buttons = 0, r.frames(30);
            CHECK(!shows(r) && r.shows("it stays in Settings, Updates"));
            world().buttons = left, r.frames(3), CHECK(world().seenByGame & left);
            world().buttons = 0, r.frames(3000), CHECK(!shows(r) && r.shownNothing());
            r.open(), r.to({"Settings", "Updates"}), CHECK(world().chosenRow() == "Update now" && r.shows("9.0.0"));
        }, looked);
        CHECK(r.console.wanted.size() == 1 && r.console.files.empty());
    }
    { // A thumb that was there before the popup still means the game.
        Run r;
        start(r), r.console.internetTakes = 6000;
        r.console.at(Run::ready, [&] { CHECK(!shows(r)), world().buttons = right; });
        r.play([&] { r.frames(100), CHECK(shows(r) && (world().seenByGame & right) && r.console.wanted.size() == 1), world().buttons = 0; }, looked + 4000);
    }
    { // The menu comes first. The popup waits for it, and makes room for it.
        Run r;
        start(r);
        r.console.at(Run::ready - 2000, [&] { r.open(); });
        r.play([&] {
            r.frames(60), CHECK(!shows(r) && r.shows("Settings"));
            r.back(), r.frames(60), CHECK(shows(r));
            r.open(), r.frames(20), CHECK(!shows(r) && r.shows("Settings"));
            r.back(), r.frames(60), CHECK(!shows(r));
        }, looked);
    }
    { // Nobody answers.
        Run r;
        start(r);
        r.play([&] { r.frames(60), CHECK(shows(r)), r.frames(2100), CHECK(!shows(r)); }, looked);
    }
    { // While it loads it takes no button, and after a moment only the number is left.
        Run r;
        start(r);
        r.console.at(looked, [&] { r.console.internetTakes = 20000, r.frames(60), r.press(right, 50); });
        r.console.at(looked + 5000, [&] { r.frames(3), CHECK(r.shows("Loading")), world().buttons = left | right, r.frames(3), CHECK(world().seenByGame == (left | right)), world().buttons = 0, r.frames(3); });
        r.play([&] { CHECK(!r.shows("Loading") && r.shows(" %")); }, looked + 12000);
    }
    for (const int language : {0, 1}) { // how it looks, in the List
        Run r(Run::list);
        chancla::Saved s;
        std::memcpy(&s, r.disk.data(), sizeof s);
        s.option[19] = language, s.seal();
        std::memcpy(r.disk.data(), &s, sizeof s);
        release(r.console, "v9.0.0", file, {Trouble::Cut, "", {}}), r.console.source = {chancla::Origin::Manager, {"/data/pldmgr/payloads/local/chancla/Chancla.elf"}};
        const auto save = [&](const std::string& what) { std::ofstream("build/pictures/popup-" + what + (language ? "-fr" : "") + ".svg") << world().svg("<use href='#scene'/>"); };
        r.console.internetTakes = 4000;
        r.console.at(looked + 3000, [&] {
            r.frames(60), save("ask");
            world().buttons = right, r.frames(28), save("hold"), r.frames(30), world().buttons = 0, r.frames(3);
        });
        r.console.at(looked + 7500, [&] { r.frames(20), save("loading"); });
        r.play([&] { r.frames(40), save("failed"), r.press(left), r.frames(30), r.open(), r.frames(20), save("menu"); }, looked + 14000);
    }
}

// The file that the player starts has to be the new one too, wherever it is. The old one only says so, and the new one does it.
void updatesTheFile() {
    using chancla::Origin, chancla::Source;
    const auto file = program();
    const std::string own = chancla::buildName;
    const Source manager = {Origin::Manager, {"/data/pldmgr/payloads/local/chancla/Chancla.elf"}}, folder = {Origin::Folder, {"/data/nexHEN/payloads/Chancla.elf"}}, device = {Origin::Device, {}};
    struct Old { Source told, found; const char* asks; };
    for (const Old& o : {Old{manager, {}, "Your file in Payload Manager is replaced too"}, Old{{}, folder, "The file that you start is replaced too"}, Old{device, {}, "You sent it from another device"}, Old{{}, {}, "The file that you start yourself stays the old one"}}) {
        Run r;
        release(r.console, "v9.0.0", file), r.console.source = o.told, r.console.found = o.found;
        r.console.store = [&](const Source&, const std::string&, const std::vector<uint8_t>&) { return CHECK(false), Fetched{}; }; // not before the new one has shown that it works here
        r.console.loader = [&](const std::vector<uint8_t>& f) { return CHECK(f == file), r.console.at(r.console.now + 900, [&] { r.console.leaveAsked = true; }), Fetched{Trouble::None, ""}; };
        r.console.at(looked, [&] { r.frames(60), CHECK(r.shows(o.asks)), r.press(right, 50); });
        r.go();
        const auto n = noteOf(r.console);
        CHECK(r.outcome == Outcome::Left && r.isClean() && r.console.searched == std::vector<std::string>{own + " 0"});
        const Source& is = o.told; // what was told at the start goes on to the new one, which searches itself
        CHECK(n && n->starts == 1 && !n->isGood && !n->done && std::string(n->from) == own && n->origin == static_cast<uint32_t>(is.origin) && (*n->path != 0) == !is.files.empty());
    }
    struct New { const char* name; Source told, found; uint32_t before; bool stores; uint32_t after; const char* says; };
    const New ways[] = {{"manager", manager, {}, 0, true, 2, "Payload Manager has it too, in place of the old file"},
                        {"manager says no", manager, {}, 0, false, 0, "Payload Manager still has the old file: why not. Until then the old file starts"},
                        {"folder", folder, {}, 0, true, 4, "It took the place of the old file: there"},
                        {"folder full", {}, folder, 0, false, 0, "The old file is still there: why not. Until then"},
                        {"found", {}, folder, 0, true, 4, "It took the place of the old file: there"},
                        {"not that one", manager, folder, 2, true, 6, "It took the place of the old file: there"}, // it was replaced there, and yet the old one came again
                        {"device", device, {}, 0, true, 0, "from another device: get the new one there too"},
                        {"device, and here", {Origin::Device, {"/data/payloads/Chancla.elf"}}, {}, 0, true, 0, "from another device: get the new one there too"},
                        {"nowhere", {}, {}, 0, true, 0, "or /data/chancla/Chancla.elf. Until then"}};
    for (const New& w : ways) {
        Run r;
        keep(r.console, own, file, 1, false);
        NoteOnDisk n = *noteOf(r.console);
        snprintf(n.from, sizeof n.from, "1.1.9"), n.done = w.before, n.origin = static_cast<uint32_t>(w.told.origin);
        if (!w.told.files.empty()) snprintf(n.path, sizeof n.path, "%s", w.told.files[0].c_str());
        r.console.writeFile("update.note", &n, sizeof n);
        r.console.found = w.found;
        bool isReady = false;
        r.console.store = [&](const Source& from, const std::string& v, const std::vector<uint8_t>& f) { return isReady = r.console.noticeHas("Ready"), CHECK(!from.files.empty() && v == own && f == file), w.stores ? Fetched{Trouble::None, "there"} : Fetched{Trouble::NotStored, "why not"}; };
        r.play([&] {
            const auto now = noteOf(r.console);
            const bool isTried = !(w.told.files.empty() && w.found.files.empty());
            if (!CHECK(r.console.noticeHas(w.says) && isReady == isTried && now && now->isGood && !now->starts && now->done == w.after && r.console.searched == std::vector<std::string>{"1.1.9 " + std::to_string(w.before)})) {
                printf("    %s, done %u\n", w.name, now ? now->done : 99);
                for (const auto& l : r.console.notices) printf("    %s\n", l.c_str());
            }
            CHECK(r.console.wanted.empty()), r.frames(3);
        }, Run::ready);
    }
    // Started from its place: nothing of the update is needed any more.
    Run done;
    keep(done.console, own, file, 0, true);
    done.play([&] { CHECK(done.console.files.empty() && done.console.searched.empty()); });
}

// Nothing newer, or no answer: nobody is bothered, and nothing is kept.
void quietLooks() {
    const std::string own = chancla::buildName;
    const auto file = program();
    const auto list = [&](const std::string& text) { return [=](const chancla::Wanted&) { return bytes(text); }; };
    const auto fails = [](Trouble t) { return [=](const chancla::Wanted&) { return Fetched{t, "pretended", {}}; }; };
    const std::pair<const char*, std::function<Fetched(const chancla::Wanted&)>> ways[] = {
        {"same", list(listOf(own, file))}, {"older", list(listOf("v1.1.0", file))}, {"older test", list(listOf("1.2.0 test 1", file))}, {"offline", nullptr}, {"certificate", fails(Trouble::NotSafe)}, {"login page", list("<html>")},
        {"too large", fails(Trouble::Refused)}, {"nothing", list("")}, {"strange", list(listOf("b99", file))}};
    for (const auto& [name, internet] : ways) {
        Run r;
        r.console.internet = internet;
        r.play([&] {
            r.frames(3);
            if (!CHECK(r.console.wanted.size() == 1 && r.shownNothing() && r.console.files.empty() && r.console.logHas("update: "))) printf("    %s\n", name);
            r.go({"Settings"}), r.find("Updates"), CHECK(!r.shows("9.0.0"));
        }, looked);
    }
    // Slow: the evening goes on meanwhile, and it can end.
    Run slow;
    slow.console.internetTakes = 60000;
    slow.play([&] { slow.open(), slow.to({"Me", "God mode"}), CHECK(slow.me().isInvincible); }, looked);
    // Switched off: it is not even asked.
    Run off;
    chancla::Saved s = off.kept();
    s.isUpdateLookOff = 1, s.seal();
    std::memcpy(off.disk.data(), &s, sizeof s);
    release(off.console, "v9.0.0", file);
    off.play([&] { CHECK(off.console.wanted.empty() && off.shownNothing()); }, looked + 20000);
}

// By hand, every answer is told.
void lookingByHand() {
    for (const bool isOnline : {true, false}) {
        Run r;
        chancla::Saved s = r.kept();
        s.isUpdateLookOff = 1, s.seal();
        std::memcpy(r.disk.data(), &s, sizeof s);
        if (isOnline) release(r.console, "v1.1.0", program());
        const auto after = [&](uint64_t ms, std::function<void()> what) { r.console.at(r.console.now + ms, std::move(what)); };
        r.console.at(Run::ready, [&] {
            r.open(), r.to({"Settings", "Updates", "Update now"}), CHECK(r.shows("nothing newer")), r.to({"Look for an update"});
            after(3000, [&] {
                r.frames(3), CHECK(r.console.wanted.size() == 1);
                CHECK(isOnline ? r.shows("you have the newest version") && r.shows("you have it") : r.shows("U1: no connection to GitHub"));
                if (!isOnline) release(r.console, "v9.0.0", program()), r.to({"Look for an update"});
                after(3000, [&] {
                    r.frames(3);
                    if (!isOnline) CHECK(r.shows("&gt; 9.0.0") && r.shows("Update now") && !r.shows("HOLD D-PAD RIGHT: UPDATE"));
                    r.to({"Look at every start"}), r.back(4);
                    after(3000, [&] { r.console.leaveAsked = true; });
                });
            });
        });
        r.go();
        CHECK(r.outcome == Outcome::Left && r.isClean() && !r.kept().isUpdateLookOff);
    }
}

// Whatever goes wrong, this one stays in the game and says why.
void updatesThatFail() {
    const auto file = program(), other = program(2);
    auto shorter = file;
    shorter.resize(file.size() - 1);
    const std::vector<uint8_t> noProgram(300000, 7);
    struct Way { const char* code; Fetched answer; std::vector<uint8_t> listed; int loader; bool isKept; }; // loader: 0 none, 1 says no, 2 takes it and nothing comes
    const Way ways[] = {
        {"U5", {Trouble::Cut, "broke off", {}}, file, 0, false},       {"U1", {Trouble::NoNetwork, "gone", {}}, file, 0, false}, {"U4", {Trouble::Refused, "404", {}}, file, 0, false},
        {"U7", {Trouble::None, "another", other}, file, 0, false},     {"U7", {Trouble::None, "short", shorter}, file, 0, false}, {"U7", {Trouble::None, "no program", noProgram}, noProgram, 0, false},
        {"U2", {Trouble::NotSafe, "certificate", {}}, file, 0, false}, {"U3", {Trouble::Clock, "date", {}}, file, 0, false},     {"U8", {Trouble::None, "", {}}, file, 0, true},
        {"U9", {Trouble::None, "", {}}, file, 1, true},                {"U9", {Trouble::None, "", {}}, file, 2, true}};
    for (const Way& w : ways) {
        Run r;
        release(r.console, "v9.0.0", w.listed, w.answer);
        if (w.loader) r.console.loader = [&](const std::vector<uint8_t>&) { return w.loader == 1 ? Fetched{Trouble::NotStarted, "it says: Error", {}} : Fetched{Trouble::None, "it took the file", {}}; };
        r.console.at(looked, [&] { r.frames(60), r.press(right, 50); });
        r.console.at(looked + (w.loader == 2 ? 36000 : 8000), [&] { r.frames(20), CHECK(r.shows(std::string(w.code) + ": ") && r.shows("THE UPDATE DID NOT WORK") && r.shows("HOLD D-PAD RIGHT: TRY AGAIN")), r.press(left), r.frames(30), CHECK(r.shownNothing()); });
        r.console.at(looked + 38000, [&] { r.go({"Settings", "Help and problems", "Last problems"}), CHECK(r.shows(std::string(w.code) + " Update: ")), r.go({"Me", "God mode"}), CHECK(r.me().isInvincible); });
        r.console.at(looked + 50000, [&] {
            if (!CHECK(r.console.files.contains("Chancla.elf") == w.isKept && r.console.files.contains("update.note") == w.isKept)) printf("    %s %s\n", w.code, w.answer.detail.c_str());
            // And again, now that it works. What is here already is not fetched once more.
            release(r.console, "v9.0.0", file);
            r.console.loader = [&](const std::vector<uint8_t>& f) { return CHECK(f == file), r.console.at(r.console.now + 900, [&] { r.console.leaveAsked = true; }), Fetched{Trouble::None, "", {}}; };
            if (w.listed != file) return void(r.console.leaveAsked = true);
            r.go({"Settings", "Updates", "Update now"});
        });
        r.go();
        CHECK(r.outcome == Outcome::Left && r.isClean() && r.console.wanted.size() == (w.isKept || w.listed != file ? 2u : 3u));
    }
    // No room on the disk: it works for this time.
    Run full;
    full.console.diskIsFull = true;
    release(full.console, "v9.0.0", file);
    full.console.loader = [&](const std::vector<uint8_t>& f) { return CHECK(f == file), full.console.at(full.console.now + 900, [&] { full.console.leaveAsked = true; }), Fetched{Trouble::None, "", {}}; };
    full.console.at(looked, [&] { full.frames(60), full.press(right, 50); });
    full.go();
    CHECK(full.outcome == Outcome::Left && full.isClean() && full.console.files.empty());
}

// Found, and then the next look gives nonsense: what was found can still be had.
void updateStays() {
    Run r;
    const auto file = program();
    release(r.console, "v9.0.0", file);
    bool isGiven = false;
    r.console.loader = [&](const std::vector<uint8_t>& f) { return isGiven = f == file, r.console.at(r.console.now + 900, [&] { r.console.leaveAsked = true; }), Fetched{Trouble::None, ""}; };
    r.console.at(looked, [&] {
        r.console.internet = [&](const chancla::Wanted& w) { return w.url.ends_with(".json") ? bytes("<html>") : bytes(std::string(file.begin(), file.end())); };
        r.open(), r.to({"Settings", "Updates", "Look for an update"});
        r.console.at(r.console.now + 4000, [&] { r.frames(3), CHECK(r.shows("U6") && r.shows("9.0.0")), r.to({"Update now"}); });
    });
    r.go();
    CHECK(r.outcome == Outcome::Left && isGiven && r.isClean());
}

// The game closes, or somebody takes the menu out, in the middle of it.
void updateCutShort() {
    for (const int way : {0, 1, 2, 3}) {
        Run r;
        r.console.internetTakes = 5000;
        release(r.console, "v9.0.0", program());
        r.console.loader = [](const std::vector<uint8_t>&) { return Fetched{Trouble::None, "", {}}; };
        const auto stop = [&] { way % 2 ? r.console.die() : void(r.console.leaveAsked = true); };
        r.console.at(looked + 4000, [&] { r.frames(60), r.press(right, 50); });
        r.console.at(looked + (way < 2 ? 7000 : 12000), [&] { r.console.leaveAsked = false, CHECK(r.console.wanted.size() == 2), stop(); });
        r.go();
        CHECK(r.outcome == (way % 2 ? Outcome::GameClosed : Outcome::Left) && r.rulesKept());
        CHECK(r.console.files.contains("update.note") == (way >= 2));
        CHECK(r.console.writesWhenDead == 0);
    }
}

// The file that is started each evening stays the old one. It makes room for the one that was fetched, when that one is good.
void handingOver() {
    const auto file = program();
    const std::string own = chancla::buildName;
    enum Loader { none, refuses, silent, starts };
    struct Way { const char* name; std::string version; uint32_t before; bool isGood; Loader loader; bool isOver; int after; }; // after: what the note says then, -1: there is none
    const Way ways[] = {{"good", "9.0.0", 0, true, starts, true, 1},     {"failed once", "9.0.0", 1, true, starts, true, 2}, {"failed twice", "9.0.0", 2, true, starts, false, 2}, {"never good", "9.0.0", 1, false, starts, false, 1},
                        {"no loader", "9.0.0", 0, true, none, false, 0}, {"refused", "9.0.0", 0, true, refuses, false, 1},  {"does not come", "9.0.0", 0, true, silent, false, 1}, {"older", "1.1.0", 0, true, starts, false, -1},
                        {"this one, new", own, 1, false, starts, false, 0}, {"this one, again", own, 2, true, starts, false, 0}};
    for (const Way& w : ways) {
        Run r;
        keep(r.console, w.version, file, w.before, w.isGood);
        r.console.source = {chancla::Origin::Device, {}};
        int given = 0;
        r.console.loader = [&](const std::vector<uint8_t>& f) {
            given++, CHECK(f == file);
            if (w.loader == starts) r.console.at(r.console.now + 1500, [&] { r.console.leaveAsked = true; });
            return w.loader == none ? Fetched{Trouble::NoLoader, ""} : w.loader == refuses ? Fetched{Trouble::NotStarted, ""} : Fetched{Trouble::None, ""};
        };
        if (!w.isOver) r.console.at(Run::ready + 40000, [&] { CHECK(r.console.noticeHas("Ready")), r.console.leaveAsked = true; });
        r.go();
        const auto note = noteOf(r.console);
        if (!CHECK(r.outcome == (w.isOver ? Outcome::HandedOver : Outcome::Left) && (note ? static_cast<int>(note->starts) : -1) == w.after && isUntouched())) printf("    %s: %d, %d\n", w.name, static_cast<int>(r.outcome), note ? static_cast<int>(note->starts) : -1);
        if (w.isOver) CHECK(r.console.writes == 0 && given == 1 && note && std::string(note->from) == own && note->origin == static_cast<uint32_t>(chancla::Origin::Device));
        if (w.version == own) CHECK(note && note->isGood && given == 0);
    }
    // A file that is not whole is never started.
    Run broken;
    keep(broken.console, "9.0.0", file, 0, true), broken.console.files["Chancla.elf"][5000] ^= 1;
    broken.console.loader = [](const std::vector<uint8_t>&) { return CHECK(false), Fetched{}; };
    broken.play([&] { CHECK(broken.console.files.empty()); });
    // Somebody starts this older one while the new one runs: that is what he wants.
    for (const uint32_t before : {0u, 1u}) { // the newer one was only on its way: that was somebody who did not want to wait
        Run wanted_;
        keep(wanted_.console, "9.0.0", file, before, true), wanted_.console.isLocked = true;
        wanted_.console.loader = [](const std::vector<uint8_t>&) { return CHECK(false), Fetched{}; };
        wanted_.console.at(1500, [&] { wanted_.console.isLocked = false; });
        wanted_.play([&] { CHECK(wanted_.console.askedOther == 1 && wanted_.console.files.empty() == !before); }, Run::ready + 3000);
    }
    // Started, and the game never was: not its fault. It closed in the middle of going in: that counts.
    Run idle;
    keep(idle.console, own, file, 1, true), idle.console.isStarted = false;
    idle.go();
    CHECK(idle.outcome == Outcome::NoGame && noteOf(idle.console)->starts == 0);
    Run dies;
    keep(dies.console, own, file, 1, true);
    dies.console.at(Run::ready - 5000, [&] { dies.console.die(); });
    dies.go();
    CHECK(dies.outcome == Outcome::GameClosed && noteOf(dies.console)->starts == 1);
}

void gadgets() {
    Run r;
    r.play([&] {
        const Handle car = r.drive(), other = r.traffic(100, 212);
        r.go({"My vehicle", "Gadgets"});
        r.set("Invisible vehicle", 2), r.frames(30);
        CHECK(world().extra(car).alpha == 0);
        r.set("Invisible vehicle", -1), r.frames(30);
        CHECK(world().extra(car).alpha == 60);
        r.set("Invisible vehicle", -1), r.frames(5);
        CHECK(world().extra(car).alpha == 255);

        r.set("No collisions", 1), r.frames(20);
        CHECK(world().passes.contains({other, car}));
        const Handle poor = world().make(3, 0x3333333333333333, {102, 208, World::ground + 1}, 0, 3);
        r.frames(20);
        CHECK(!world().passes.contains({poor, car}));
        r.set("No collisions", 1), r.frames(20);
        CHECK(world().passes.contains({poor, car}) && world().passes.contains({other, car}));
        r.set("No collisions", -2), r.frames(5);
        CHECK(world().passes.empty());
        r.set("No collisions", 1), r.frames(20);
        world().setPlace(other, {100, 900, World::ground + 0.6f}), r.frames(100);
        CHECK(!world().passes.contains({other, car})); // far away it is solid again
    });
    CHECK(world().passes.empty());
}

void vehicleGuns() {
    Run r;
    r.play([&] {
        const Handle car = r.drive();
        world().extra(car).velocity = {};
        r.go({"My vehicle", "Gadgets"});
        r.set("Vehicle guns", 1), r.back(4), r.frames(20);
        const auto hold = [&](uint32_t b, int n) { world().buttons = b, r.frames(n), world().buttons = 0, r.frames(3); };
        const int before = world().calls[Fact::Bullet];
        hold(l3, 30);
        CHECK(world().calls[Fact::Bullet] - before >= 5);
        const int after = world().calls[Fact::Bullet];
        hold(r1, 30);
        CHECK(world().calls[Fact::Bullet] == after);
        for (int kind = 2; kind <= 6; kind++) {
            r.go({"My vehicle", "Gadgets"}), r.set("Vehicle guns", 1), r.back(4), r.frames(120);
            const int blows = world().calls[Fact::Explode];
            hold(l3, 60), r.frames(400);
            CHECK(world().calls[Fact::Explode] > blows);
        }
        r.go({"My vehicle", "Gadgets"}), r.set("Button", 1), r.set("Aim", 2), r.back(4), r.frames(20);
        const int blows = world().calls[Fact::Explode];
        hold(l3, 60), r.frames(400);
        CHECK(world().calls[Fact::Explode] == blows);
        hold(r1, 60), r.frames(400);
        CHECK(world().calls[Fact::Explode] > blows);
    });
    CHECK(world().count(4) == 0);
}

void revengeOn() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const auto foe = [&](float y) {
            const Handle h = world().make(3, 0x3333333333333333, {100, y, World::ground + 1}, 0, 3);
            world().extra(h).fights = world().player;
            return h;
        };
        const Handle peaceful = world().make(3, 0x3333333333333333, {104, 210, World::ground + 1}, 0, 3), hunter = foe(215);
        world().extra(peaceful).flags[-2] = true; // shoots, but not at us
        r.go({"Me", "Superpowers"});
        r.set("Revenge", 1), r.frames(30);
        CHECK(!world().extra(hunter).isBurning && !world().extra(peaceful).isBurning);
        world().extra(hunter).flags[-2] = true, r.frames(20);
        CHECK(world().extra(hunter).isBurning && !world().extra(peaceful).isBurning);
        r.set("Revenge", 1);
        const Handle second = foe(212);
        world().extra(second).flags[-2] = true, r.frames(12);
        CHECK(world().extra(second).velocity.z > 3 || world().place(second).z > World::ground + 1.5f);
        r.set("Revenge", 3);
        const Handle third = foe(208);
        world().hurtBy = third, r.frames(40); // without a shot that we saw
        CHECK(world().extra(third).isDead && !world().extra(peaceful).isDead && world().hurtBy.low == 0);
    });
}

void wearing() {
    Run r;
    r.play([&] {
        world().setPlace(world().player, {100, 200, World::ground + 1});
        const auto things = [&] { return world().all(4); };
        r.go({"Me", "Clothes", "Wear anything", "Ready-made", "Traffic cone"}), r.frames(60);
        CHECK(things().size() == 1);
        const Handle cone = things()[0];
        CHECK(world().extra(cone).attachedTo == world().player && world().extra(cone).bone == 40);
        // The pretended bone has up on its x, ahead on its y.
        CHECK(world().extra(cone).offset.x > 0.1f && std::abs(world().extra(cone).offset.z) < 0.3f);
        // Its front, the lower end of its y, looks where the body does: the y of the bone.
        const auto front = [&](Handle h) {
            const V t = world().extra(h).turned;
            return -std::cos(t.z) * std::cos(t.x);
        };
        CHECK(front(cone) > 0.9f);
        r.to({"Surfboard"}), r.frames(60);
        CHECK(things().size() == 2);
        r.to({"Traffic cone"}), r.frames(10); // once more: off
        CHECK(things().size() == 1 && world().modelOf(things()[0]) == 0xc1114394a87fb245 && world().extra(things()[0]).bone == 12);
        r.to({"Boombox"}), r.frames(60);
        CHECK(things().size() == 2 && std::ranges::any_of(things(), [](Handle h) { return world().extra(h).bone == 61; }));
        r.to({"Boombox"}), r.frames(10), CHECK(things().size() == 1);
        r.back();
        const V was = world().extra(things()[0]).offset;
        r.set("Down, up", 5), r.frames(5);
        CHECK(std::abs(world().extra(things()[0]).offset.x - was.x - 0.1f) < 0.01f);
        r.set("Where", 1), r.frames(5);
        CHECK(r.shows("Over the head") || r.shows("On the chest"));
        // Another body: it goes along.
        const Handle now = world().make(3, 0x3333333333333333, {103, 200, World::ground + 1}, 0, 3);
        world().player = now, r.frames(60);
        CHECK(world().extra(things()[0]).attachedTo == now);
        // The game took it away: a new one comes.
        world().destroy(things()[0]), r.frames(120);
        CHECK(things().size() == 1 && world().extra(things()[0]).attachedTo == now);
        r.to({"Take everything off"}), r.frames(10);
        CHECK(things().empty());
        r.to({"Ready-made", "Pumpkin head"}), r.frames(60);
        CHECK(things().size() == 1);
    });
    CHECK(r.console.logHas("wear: On the head, bone 40, good, up 1 0 0") && !r.console.logHas(", not used"));
    CHECK(world().count(4) == 0);
}

struct Test { std::string name; std::function<void()> run; };
std::vector<Test> tests() {
    std::vector<Test> all = {
        {"ways in", waysIn}, {"hidden code", hiddenCode}, {"refusals", refusals}, {"a missing option", missingOption}, {"moved natives", movedNatives}, {"another menu is in", anotherMenuIsIn}, {"damaged file", damagedFile}, {"sent before the game", sentBeforeTheGame},
        {"paused while loading", pausedWhileLoading}, {"the HUD is missing", hudIsMissing}, {"replacing a running build", replacing}, {"replacing an orphan", replacingAnOrphan},
        {"another tool after us", anotherToolComesAfterUs}, {"closed during a power", closedDuringAPower},
        {"version numbers", versionNumbers}, {"updating", updating}, {"update popup", updatePopup}, {"updates the file", updatesTheFile}, {"update stays", updateStays}, {"quiet looks", quietLooks}, {"looking by hand", lookingByHand}, {"updates that fail", updatesThatFail}, {"update cut short", updateCutShort}, {"handing over", handingOver}};
    const std::vector<Test> both = {{"many threads", manyThreads}, {"page tables", pageTables}, {"search bar", searchBar}, {"quick wheel", quickWheel}, {"giant and tiny", giantAndTiny}, {"portals", throughPortals}, {"disasters", disasters}, {"chaos mode", chaosMode}, {"hero sets", heroSets}, {"usual controls", usualControls}, {"usual controls in the Deck", usualDeck}, {"usual controls in the List", usualList}, {"D-pad only in the List", padOnlyList}, {"everybody runs", everybodyRuns}, {"six stars", sixStars}, {"police at six", policeAtSix}, {"quick buttons", quickButtons}, {"story mode only", storyModeOnly}, {"ramp at the back", rampAtTheBack}, {"ramp that is not solid", hollowRamp}, {"D-pad only", padOnlyControls}, {"last problems", lastProblems}, {"money", money}, {"stars", starsAndPolice}, {"moves", moves}, {"other ways to open", otherWaysToOpen}, {"pause", pauseHidesAndGivesBack},
        {"another save", anotherSaveIsLoaded}, {"refused objects", engineRefusesObjects}, {"settings stay", settingsStay}, {"browsing", browsing}, {"body", body},
        {"stars that need more", starsThatNeedMore}, {"vehicles", vehicles}, {"weapons", weapons}, {"special shots", specialShots}, {"people and things", peopleAndThings}, {"bodyguards", bodyguards}, {"copies", copies}, {"other bodies", otherBodies}, {"armour", armourWithVest}, {"clothes shop", clothesShop}, {"moving things", movingThings}, {"older settings", olderSettings}, {"french", french}, {"your vehicles", yourVehicles}, {"travelling", travelling}, {"shakes and focus", shakesAndFocus}, {"endless focus", endlessFocus}, {"training", training}, {"nitro, bike, speed", nitroBikeAndSpeed}, {"rapid fire", rapidFire}, {"through walls", throughWalls}, {"the world", theWorld},
        {"ramp car", rampCar}, {"other toys", otherToys}, {"dominoes", dominoes}, {"snake", snake}, {"huge ramp", hugeRamp}, {"looping", looping}, {"gravity gun", gravityGun}, {"tornado", tornado}, {"bowling rules", bowlingRules}, {"bowling", bowling}, {"bowling by hand", bowlingByHand}, {"flying car", flyingCar}, {"superpowers", superpowers}, {"convoy", convoy}, {"autopilot", autopilot}, {"driving tuner", drivingTuner}, {"how they drive", howTheyDrive}, {"aim lock", aimLock}, {"aim picks", aimPicks}, {"amounts", amounts}, {"rewind twice", rewindTwice}, {"fights our way", fightsOurWay}, {"real zombies", realZombies}, {"strikes", strikes}, {"steady aim", steadyAim}, {"bank vault", bankVault}, {"restricted areas", restrictedAreas}, {"car workshop", carWorkshop}, {"gun workshop", gunWorkshop}, {"doors and switches", doorsAndSwitches}, {"under water", underWater}, {"ufo", ufo}, {"chaos", chaos}, {"enemies", enemies}, {"powers that meet", powersThatMeet}, {"moved rows", movedRows}, {"new look once", newLookOnce}, {"all off", allOff}, {"cancelled in time", cancelledInTime}, {"nobody there", nobodyThere}, {"settings are kept", settingsAreKept}, {"two from the garage", twoFromTheGarage}, {"behind the dead", behindTheDead}, {"games", games}, {"taxi", taxiJob}, {"getaway", getawayJob}, {"guards in a two-seater", guardsInTwoSeater}, {"locked doors", lockedDoors}, {"gates of the game", gatesOfTheGame}, {"criminal profile", criminalProfile}, {"profile is told", profileIsTold}, {"meteor cars", meteorCars}, {"drone", droneFlies}, {"gadgets", gadgets}, {"vehicle guns", vehicleGuns}, {"revenge", revengeOn}, {"wearing things", wearing}, {"quick button", quickButton}, {"a long session", longSession}, {"pictures", pictures}};
    all.insert(all.end(), both.begin(), both.end());
    for (int i = 0; i < 8; i++) all.push_back({"breaks anywhere " + std::to_string(i), [i] { breaksAnywhere(i, 8); }});
    const char* const evenings = getenv("EVENINGS"); // how many, for more than the usual ones
    for (uint32_t i = 1; i <= static_cast<uint32_t>(evenings ? atoi(evenings) : 12); i++) all.push_back({"long evening " + std::to_string(i), [i] { monkey(i); }});
    return all;
}

}

int main(int argc, char** argv) {
    const auto all = tests();
    if (argc > 1 && std::strcmp(argv[1], "list") == 0) {
        for (const auto& t : all) printf("%s\n", t.name.c_str());
        return 0;
    }
    std::ifstream file(argv[1], std::ios::binary);
    guest.assign(std::istreambuf_iterator<char>(file), {});
    SimConsole::guestFile = &guest;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    for (const auto& t : all) {
        if (argc > 2 && t.name != argv[2]) continue;
        current = t.name.c_str();
        const int before = failures;
        t.run();
        printf("%s  %s\n", failures == before ? "ok  " : "FAIL", t.name.c_str());
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
