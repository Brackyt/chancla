#include "session.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

namespace chancla {

namespace {

constexpr int second = 1000, minute = 60 * second;
constexpr int readWrite = 3;

// Of 8 bytes of code only the 4 of the distance are written, wherever among them they are, so that a thread sees the old or the
// new target of a call.
bool writeDistance(Console& console, int pid, uint64_t at, uint64_t from, uint64_t to) {
    const uint64_t changed = from ^ to;
    if (!changed) return true;
    const int first = std::min(std::countr_zero(changed) / 8, 4), last = 7 - std::countl_zero(changed) / 8;
    const auto distance = static_cast<uint32_t>(to >> (8 * first));
    return last < first + 4 && console.writeCode(pid, at + static_cast<uint64_t>(first), &distance, 4) && console.value<uint64_t>(pid, at) == to;
}

void set(uint64_t& at, Wish wish) { __atomic_store_n(&at, static_cast<uint64_t>(wish), __ATOMIC_RELEASE); }

}

std::string hex(uint64_t v) {
    char text[20];
    snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(v));
    return text;
}

bool Console::readSurely(int pid, uint64_t from, void* to, size_t size) {
    std::vector<uint8_t> a(size, 0xcc), b(size, 0x33);
    if (!read(pid, from, a.data(), size) || !read(pid, from, b.data(), size)) return false;
    // What moves in between is not nonsense: then a third look has to agree with one of the two.
    if (a != b) {
        std::vector<uint8_t> c(size, 0x5a);
        if (!read(pid, from, c.data(), size) || (c != a && c != b)) return false;
        a = c;
    }
    std::memcpy(to, a.data(), size);
    return true;
}

void Session::say(const std::string& text) {
    console_.log("notice: " + text);
    console_.notify("Chancla: " + text);
}

Outcome Session::run() {
    constexpr int patience = 3 * minute;
    updater_.remember();
    bool isAlone = true;
    if (!console_.takeLock()) {
        isAlone = false;
        // An older build is at work. It undoes everything itself and makes room, without a restart of the game.
        console_.notify("Chancla: replacing the build that is running. Stay in the game.");
        console_.askLeave();
        int waited = 0;
        while (!console_.takeLock()) {
            console_.sleep(250);
            if ((waited += 250) < patience) continue;
            console_.notify("Chancla: the older build does not go away. Close the game, then send this again.");
            return Outcome::AlreadyRunning;
        }
        console_.log("the older build made room");
    }
    console_.forgetLeave();
    console_.log(std::string("build ") + buildName);
    if (!image_.isGood()) {
        say("This file is damaged. Nothing was changed.");
        return Outcome::NotPlaced;
    }
    if (!isAlone) updater_.isWanted();
    else if (updater_.handOver()) return Outcome::HandedOver;
    updater_.begins();
    // A game can close while it starts and come back. That is no reason to be sent again.
    for (;;) {
        if (const auto end = waitForGame()) return *end;
        const auto end = waitForStory();
        if (!end) break;
        if (*end != Outcome::GameClosed) return *end;
        console_.log("the game closed before story mode, waiting for the next start");
    }
    updater_.goesIn();
    if (const auto end = place()) return *end;
    if (const auto end = climb()) return *end;
    return watch();
}

std::optional<Outcome> Session::waitForGame() {
    constexpr int poll = 500, patience = 10 * minute, loading = minute;
    std::string why, last;
    int waited = 0, loadingFor = 0;
    for (;; console_.sleep(poll)) {
        const auto running = console_.findGame();
        if (!running) {
            if (waited == 0) say("Waiting for GTA VI.");
            loadingFor = 0;
            if ((waited += poll) > patience) {
                say("The game did not start. Send this again when it runs.");
                return Outcome::NoGame;
            }
            continue;
        }
        game_ = Game{};
        game_.pid = running->pid, game_.title = running->title;
        why.clear();
        const Verdict verdict = inspector_.inspect(game_, why);
        if (why != last) console_.log(game_.title + ", pid " + std::to_string(game_.pid) + ", at " + hex(game_.base) + ": " + (last = why));
        switch (verdict) {
        case Verdict::Good: return std::nullopt;
        case Verdict::Closed: continue;
        case Verdict::Ours:
            if (takeOutOld()) continue;
            say("An older build is stuck in the game. Please close the game, then send this again.");
            return Outcome::Refused;
        case Verdict::Starting:
            if ((loadingFor += poll) <= loading) continue;
            say("The game does not look as expected (" + why + "). Nothing was changed.");
            return Outcome::Refused;
        case Verdict::Unknown: say("This version of the game is new to Chancla. Nothing was changed. Please report it, with the log."); return Outcome::Refused;
        case Verdict::Occupied: say("Another menu is in the game. Restart the game without it. Nothing was changed."); return Outcome::Refused;
        case Verdict::Wrong: say("Something in the game is not where it should be. Nothing was changed. See the log."); return Outcome::Refused;
        }
    }
}

// The player is there and in control, nothing loads, and frames go by: all of it for a whole second.
std::optional<Outcome> Session::waitForStory() {
    constexpr int poll = 100, patience = 15 * minute, calm = second, stall = 2 * second;
    int calmFor = 0, still = stall;
    std::optional<uint32_t> frame;
    std::string last;
    for (int waited = 0; waited < patience; waited += poll) {
        console_.sleep(poll);
        if (!isAlive()) return Outcome::GameClosed;
        const auto now = console_.value<uint32_t>(game_.pid, game_.at(Fact::FrameFlip));
        still = now && frame && now != frame ? 0 : still + poll;
        frame = now;
        const auto zero = [&](Fact fact) { return console_.value<uint32_t>(game_.pid, game_.at(fact)) == 0u; };
        const char* missing = console_.value<uint64_t>(game_.pid, game_.at(Fact::PlayerPointer)).value_or(0) == 0 ? "a player"
                              : !zero(Fact::Loading)                                                              ? "the end of loading"
                              : !zero(Fact::Focus)                                                                ? "the world around the player"
                              : console_.value<uint8_t>(game_.pid, game_.at(Fact::Warp)) != uint8_t{0}            ? "the player to arrive"
                              : still >= stall                                                                    ? "frames"
                                                                                                                  : nullptr;
        if (missing && last != missing) console_.log(std::string("story: waiting for ") + (last = missing));
        if (missing && waited == 5 * second) say("Ready to go in as soon as you play in story mode.");
        calmFor = missing ? 0 : calmFor + poll;
        if (calmFor >= calm) {
            console_.log("story: the player is in control");
            return std::nullopt;
        }
    }
    say("Story mode did not start. Send this again there. Nothing was changed.");
    return Outcome::NoStory;
}

void Session::loadSaved() {
    constexpr size_t most = 1 << 20;
    Saved& s = link().saved;
    std::memset(&s, 0, sizeof s);
    std::vector<uint8_t> file(most);
    file.resize(console_.readSaved(file.data(), most));
    std::memcpy(&s, file.data(), std::min(file.size(), sizeof s));
    more_.clear();
    if (Saved::isLonger(file.data(), file.size())) {
        more_.assign(file.begin() + sizeof s, file.end());
        console_.log("saved: settings are back, a later build kept more, that stays");
    } else if (s.isGood(file.size())) {
        console_.log("saved: settings are back");
    } else {
        std::memset(&s, 0, sizeof s);
        if (file.empty()) {
            console_.log("saved: nothing kept yet");
        } else {
            console_.putSavedAside();
            say("Your settings cannot be read. They were put aside, and new ones begin.");
        }
    }
    s.magic = Saved::goodMagic, s.bytes = sizeof s;
    savedTurn_ = 0;
}

// The game's side changes it at any time. A copy is good when nothing moved while it was made.
void Session::storeSaved(bool now) {
    constexpr uint64_t quiet = 700;
    Link& l = link();
    const uint32_t turn = get(l.savedTurn);
    if (turn == savedTurn_ || (turn & 1 && !now)) return;
    if (!savedAt_) savedAt_ = console_.nowMs();
    if (!now && console_.nowMs() - savedAt_ < quiet) return;
    static Saved copy;
    std::memcpy(&copy, &l.saved, sizeof copy);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (get(l.savedTurn) != turn && !now) return;
    std::vector<uint8_t> file(sizeof copy + more_.size());
    copy.magic = Saved::goodMagic, copy.bytes = static_cast<uint32_t>(file.size());
    std::memcpy(file.data(), &copy, sizeof copy);
    std::ranges::copy(more_, file.begin() + sizeof copy);
    copy.check = Saved::sumOf(file.data(), copy.bytes);
    std::memcpy(file.data(), &copy, 16);
    if (!console_.writeSaved(file.data(), file.size())) console_.log("saved: the file could not be written");
    savedTurn_ = turn, savedAt_ = 0;
}

void Session::fillLink() {
    Link& l = link();
    l.magic = Link::goodMagic;
    l.bytes = sizeof(Link);
    l.stage = Stage::Pulse;
    l.wish = static_cast<uint64_t>(Wish::Sleep);
    for (uint32_t i = 0; i < factCount; i++) l.live[i] = game_.usable(static_cast<Fact>(i));
    l.codeStart = game_.base;
    l.codeEnd = game_.base + game_.version->codeSize;
    l.cyclesPerMs = console_.cyclesPerMs();
    l.clock = console_.testClock();
    snprintf(l.version, sizeof l.version, "%s", game_.version->name);
    l.isTried = game_.version->isTried && !game_.isHidden;
    snprintf(l.build, sizeof l.build, "%s", buildName);
    loadSaved();
    console_.log("place: " + std::to_string(image_.size() / 1024) + " KB at " + hex(there_) + ", " + std::to_string(l.cyclesPerMs) + " cycles in a ms");
}

// A call can only reach 2 GB far, so our memory has to be near the game's code.
uint64_t Session::freePlace() const {
    constexpr uint64_t first = 0x10000000, last = 0xf0000000, step = 0x4000000, reach = 0x7f000000, room = 0x10000;
    const uint64_t size = image_.size() + room;
    const auto map = console_.map(game_.pid);
    if (map.empty()) return 0;
    for (uint64_t at = first; at <= last; at += step) {
        const bool isInGame = at + size > game_.base - room && at < game_.base + 0x10000000;
        const uint64_t far = at < game_.base ? game_.base + game_.version->codeSize - at : at + size - game_.base;
        if (isInGame || far > reach) continue;
        if (std::ranges::none_of(map, [&](const Range& r) { return r.start < at + size && r.end > at - room; })) return at;
    }
    return 0;
}

// For a moment, one call of the game leads into a few bytes at the unused end of its code. They open our memory, tell
// that they did, and go on to where the call wanted to go. Then both are put back.
std::string Session::placeByGame() {
    constexpr uint64_t roomSize = 0xa0;
    if (!game_.isCallFree) return "the call is not the game's own";
    uint8_t zeros[roomSize] = {}, seen[roomSize];
    const uint64_t roomAt = game_.version->live(game_.version->room, game_.base);
    if (!console_.readSurely(game_.pid, roomAt, seen, roomSize) || std::memcmp(seen, zeros, roomSize) != 0) return "the unused end of the code is in use";
    const uint64_t open = console_.systemFunction(game_.pid, "shm_open"), map = console_.systemFunction(game_.pid, "mmap"), close = console_.systemFunction(game_.pid, "close");
    if (!open || !map || !close) return "the game has no function to open memory";
    const uint64_t to = freePlace();
    if (!to) return "no free place near the code";
    char name[8] = {};
    if (memory_.name.size() > 7) return "the name is too long";
    std::memcpy(name, memory_.name.data(), memory_.name.size());

    std::vector<uint8_t> code;
    const auto add = [&](std::initializer_list<uint8_t> bytes) { code.insert(code.end(), bytes); };
    const auto number = [&](auto v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); code.insert(code.end(), p, p + sizeof v); };
    uint64_t nameNumber;
    std::memcpy(&nameNumber, name, 8);
    add({0x53, 0x57, 0x56, 0x52});                   // push rbx, rdi, rsi, rdx
    add({0x48, 0xb8}), number(nameNumber);           // mov rax, name
    add({0x50, 0x48, 0x89, 0xe7});                   // push rax; mov rdi, rsp. The stack is now a multiple of 16
    add({0xbe}), number(uint32_t{2});                // mov esi, read and write
    add({0x31, 0xd2});                               // xor edx, edx
    add({0x48, 0xb8}), number(open), add({0xff, 0xd0}); // call shm_open
    add({0x85, 0xc0, 0x78, 0});                      // no file: to the end
    const size_t jumpAt = code.size();
    add({0x89, 0xc3});                               // mov ebx, eax
    add({0xbf}), number(static_cast<uint32_t>(to));  // mov edi, place
    add({0xbe}), number(static_cast<uint32_t>(image_.size()));
    add({0xba}), number(uint32_t{readWrite});
    add({0xb9}), number(uint32_t{0x91});             // shared, at this place, but not over something else
    add({0x41, 0x89, 0xd8, 0x45, 0x31, 0xc9});       // mov r8d, ebx; xor r9d, r9d
    add({0x48, 0xb8}), number(map), add({0xff, 0xd0}); // call mmap
    add({0x48, 0x3d}), number(static_cast<uint32_t>(to)); // cmp rax, place
    add({0x75, 3, 0x48, 0x89, 0x00});                // when it is there, its own first word says so
    add({0x89, 0xdf});                               // mov edi, ebx
    add({0x48, 0xb8}), number(close), add({0xff, 0xd0});
    code[jumpAt - 1] = static_cast<uint8_t>(code.size() - jumpAt);
    add({0x58, 0x5a, 0x5e, 0x5f, 0x5b});             // pop all
    const uint64_t callAt = game_.at(Fact::FrameCall), lock = game_.version->live(game_.row(Fact::FrameCall).extra, game_.base);
    add({0xe9}), number(static_cast<int32_t>(lock - (roomAt + code.size() + 4))); // jmp to where the call wanted to go
    if (code.size() > roomSize || to >= 1ull << 31) return "the way in does not fit";

    // Fills it with zeros again, as it was.
    const auto clear = [&] {
        for (int tries = 0; tries < 10 && isAlive(); tries++, console_.sleep(30))
            if (console_.writeCode(game_.pid, roomAt, zeros, code.size()) && console_.readSurely(game_.pid, roomAt, seen, code.size()) && std::memcmp(seen, zeros, code.size()) == 0) return;
        console_.log("place: some bytes stay at the unused end of the code. They do nothing");
    };
    auto* const answer = reinterpret_cast<uint64_t*>(memory_.here);
    __atomic_store_n(answer, 0, __ATOMIC_SEQ_CST);
    const auto old = static_cast<int32_t>(lock - (callAt + 5)), led = static_cast<int32_t>(roomAt - (callAt + 5));
    const auto lead = [&](int32_t distance) {
        int32_t now = 0;
        return console_.writeCode(game_.pid, callAt + 1, &distance, 4) && console_.readSurely(game_.pid, callAt + 1, &now, 4) && now == distance;
    };
    console_.log("place: writing " + std::to_string(code.size()) + " bytes to the unused end of the code");
    if (!console_.writeCode(game_.pid, roomAt, code.data(), code.size()) || !console_.readSurely(game_.pid, roomAt, seen, code.size()) || std::memcmp(seen, code.data(), code.size()) != 0) {
        clear();
        return "the code could not be written";
    }
    console_.log("place: leading one call there");
    const bool isLed = isAlive() && lead(led);
    for (int waited = 0; isLed && waited < 5 * second && __atomic_load_n(answer, __ATOMIC_ACQUIRE) != to && isAlive(); waited += 10) console_.sleep(10);
    const bool isThere = __atomic_load_n(answer, __ATOMIC_ACQUIRE) == to;
    // Whatever happened, the call goes back first. Only then is the way there taken away.
    bool isBack = false;
    for (int tries = 0; tries < 20 && !isBack && isAlive(); tries++) {
        isBack = lead(old);
        if (!isBack) console_.sleep(50);
    }
    console_.log(std::string("place: the call is ") + (isBack ? "as it was" : "NOT as it was"));
    if (!isBack) return isAlive() ? "stuck" : "the game closed";
    console_.sleep(100); // a thread may still be on its way through
    clear();
    if (!isThere) return isLed ? "the game did not open the memory" : "the call could not be led there";
    there_ = to;
    return "";
}

std::string Session::placeByKstuff() {
    const auto remote = [&](Remote call, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0, uint64_t e = 0, uint64_t f = 0) {
        return console_.remote(game_.pid, call, {a, b, c, d, e, f});
    };
    if (!console_.hasKstuff()) return "kstuff does not answer";
    const Answer id = remote(Remote::GetPid);
    if (!id.isGood || id.value != static_cast<uint64_t>(game_.pid)) return "kstuff does not reach the game";
    const uint64_t to = freePlace();
    if (!to) return "no free place near the code";
    const Answer file = remote(Remote::OpenShared, reinterpret_cast<uint64_t>(memory_.name.c_str()), 2);
    if (!file.isGood) return "the game could not open the memory, error " + std::to_string(file.value);
    const Answer there = remote(Remote::Map, to, image_.size(), readWrite, 0x91, file.value, 0);
    remote(Remote::Close, file.value);
    if (!there.isGood || there.value != to) return "the game could not map the memory: " + hex(there.value);
    there_ = to;
    return "";
}

// It may still be starting.
bool Session::waitForKstuff() {
    constexpr int patience = 20 * second;
    for (int waited = 0; waited < patience && isAlive(); waited += second) {
        if (console_.hasKstuff()) return true;
        if (waited == 0) say("This copy of the game needs kstuff. Waiting for it.");
        console_.sleep(second);
    }
    return false;
}

std::string Session::makeRunnable() {
    if (game_.isHidden) {
        const uint64_t code = image_.codeSize();
        if (!console_.allowRunningOnly(game_.pid, there_, code)) return "the code may not run";
        int first = 0, rest = 0;
        for (const Range& r : console_.map(game_.pid)) {
            if (r.start <= there_ && r.end >= there_ + code) first = r.protection;
            if (r.start <= there_ + code && r.end >= there_ + image_.size()) rest = r.protection;
        }
        if (first != 5 || rest != readWrite) return "the code may not run: protection " + std::to_string(first) + " and " + std::to_string(rest);
        console_.log("place: the code may run, and nothing else");
        return "";
    }
    const auto mine = [&] {
        for (const Range& r : console_.map(game_.pid))
            if (r.start <= there_ && r.end >= there_ + image_.size()) return r.protection;
        return 0;
    };
    if ((mine() & readWrite) != readWrite) return "the memory is not in the game's map";
    if (!console_.allowRunning(game_.pid, there_, image_.size()) || mine() != 7) return "the code may not run: protection " + std::to_string(mine());
    console_.log("place: the code may run");
    return "";
}

std::optional<Outcome> Session::place() {
    memory_ = console_.share(image_.size());
    std::string why = memory_.here ? "" : "the console gave no memory";
    if (why.empty() && game_.isHidden) {
        console_.log("place: with kstuff, as the code is hidden");
        why = waitForKstuff() ? placeByKstuff() : "kstuff does not answer";
    } else if (why.empty()) {
        console_.log("place: by the game's own thread");
        why = placeByGame();
        if (!why.empty() && why != "stuck" && isAlive()) {
            console_.log("place: " + why + ". Now with kstuff");
            why = placeByKstuff();
        }
    }
    if (memory_.here) console_.unname(memory_);
    if (why.empty()) {
        // First everything into our memory, then the right to run it, then the first hook.
        image_.place(memory_.here, there_);
        fillLink();
        why = makeRunnable();
    }
    if (why.empty()) return std::nullopt;
    console_.log("place: " + why);
    if (!isAlive()) return Outcome::GameClosed;
    if (game_.isHidden && why == "kstuff does not answer") return say("This copy of the game needs kstuff. Start it, then send this again. Nothing was changed."), Outcome::NotPlaced;
    say(why == "stuck" ? "Could not get in cleanly. Please close the game. See the log." : "Could not get in. Everything is as it was. See the log.");
    return Outcome::NotPlaced;
}

// Everything that is changed in the game is a pointer or a distance in 8 bytes, and is noted before it is changed.
bool Session::plant(HookId hook, Fact fact) {
    const FactRow& row = game_.row(fact);
    const uint64_t at = game_.at(fact), entry = there_ + image_.entryAt(hook);
    if (!at) return false; // not known in this version
    Planted p = {.at = row.kind == Kind::Call ? (at + 1) & ~7ull : at, .original = 0, .ours = entry, .hook = hook, .isIn = 0};
    p.original = console_.value<uint64_t>(game_.pid, p.at).value_or(0);
    uint64_t routine = p.original;
    bool isExpected = false;
    if (row.kind == Kind::Call) {
        const uint64_t place = (at + 1) & 7;
        const auto distance = static_cast<int32_t>(entry - (at + 5));
        routine = game_.version->live(row.extra, game_.base);
        int32_t before;
        std::memcpy(&before, reinterpret_cast<const uint8_t*>(&p.original) + place, 4);
        const uint8_t kind = place ? reinterpret_cast<const uint8_t*>(&p.original)[place - 1] : 0; // a call or a jump
        isExpected = place > 0 && place <= 4 && (kind == 0xe8 || kind == 0xe9) && before == static_cast<int32_t>(routine - (at + 5));
        p.ours = p.original;
        std::memcpy(reinterpret_cast<uint8_t*>(&p.ours) + place, &distance, 4);
    } else if (row.kind == Kind::Slot) {
        isExpected = routine == game_.version->live(row.extra, game_.base);
    } else {
        isExpected = routine >= 0x80000000 && routine < 1ull << 47;
    }
    // A game that closes reads as zeros. Never answer to that with a write.
    if (!isExpected || !isAlive()) return false;
    Link& l = link();
    l.cell(hook).original = routine;
    p.isIn = 1;
    l.plantedFor(hook) = p;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    console_.log(std::string("hook: ") + nameOf(fact) + " " + hex(p.original) + " -> " + hex(p.ours));
    const bool isIn = row.kind == Kind::Call ? writeDistance(console_, game_.pid, p.at, p.original, p.ours) : console_.write(game_.pid, at, entry);
    if (isIn) l.plantedBits |= 1u << hook;
    else console_.log("hook: refused");
    return isIn;
}

// Puts back what is still ours. When another tool came after us and calls us, its pointer stays, and so does our code.
bool Session::putBack(int pid, const Planted& p) {
    if (!p.isIn) return true;
    auto now = console_.value<uint64_t>(pid, p.at);
    if (now == p.original || !console_.isAlive(pid)) return true;
    const bool isCode = p.at < game_.base + game_.version->codeSize;
    bool isBack = false;
    // Looks again before each try: a game that closed in the meantime must not be written to.
    for (int tries = 0; now == p.ours && !isBack && tries < 8; tries++) {
        isBack = isCode ? writeDistance(console_, pid, p.at, p.ours, p.original) : console_.write(pid, p.at, p.original);
        if (isBack) break;
        console_.sleep(25);
        now = console_.isAlive(pid) ? console_.value<uint64_t>(pid, p.at) : std::nullopt;
        if (now == p.original) isBack = true;
    }
    console_.log("leave: " + hex(p.at) + (isBack ? " is as it was" : " holds " + hex(now.value_or(0)) + ", left alone"));
    return isBack;
}

bool Session::unplant() {
    bool isClean = true;
    for (uint32_t hook = 0; hook < hookCount; hook++) {
        Planted& p = link().plantedFor(hook);
        isClean = putBack(game_.pid, p) && isClean;
        p.isIn = 0;
    }
    return isClean;
}

// A build of ours whose loader is gone, for example after the console closed it. Its Link tells how to undo it.
bool Session::takeOutOld() {
    constexpr int poll = 100, patience = 2 * minute;
    const uint64_t at = game_.oldLink;
    const auto old = console_.value<std::array<uint8_t, offsetof(Link, live)>>(game_.pid, at);
    if (!old) return false;
    Link head = {};
    std::memcpy(&head, old->data(), old->size());
    say("Taking out the build that is still in the game. Stay in the game.");
    const uint64_t leave = static_cast<uint64_t>(Wish::Leave), sleep = static_cast<uint64_t>(Wish::Sleep);
    if (!console_.write(game_.pid, at + offsetof(Link, wish), leave)) return false;
    for (int waited = 0; isAlive() && waited < patience; waited += poll) {
        const uint32_t left = console_.value<uint32_t>(game_.pid, at + offsetof(Link, left)).value_or(0);
        if ((left & head.plantedBits) == head.plantedBits) break;
        console_.sleep(poll);
    }
    if (!isAlive()) return true;
    console_.write(game_.pid, at + offsetof(Link, wish), sleep);
    bool isClean = true;
    for (uint32_t hook = 0; hook < hookCount; hook++)
        if (head.plantedBits & 1u << hook) isClean = putBack(game_.pid, head.plantedFor(hook)) && isClean;
    console_.sleep(500);
    console_.log(std::string("the old build is ") + (isClean ? "out" : "not out"));
    return isClean || !isAlive();
}

void Session::passLog() {
    Link& l = link();
    const uint32_t next = get(l.lineNext);
    if (next - linesPassed_ > Link::lineCount) linesPassed_ = next - Link::lineCount;
    for (; linesPassed_ != next; linesPassed_++) {
        const LogLine& line = l.lines[linesPassed_ % Link::lineCount];
        if (get(line.number) != linesPassed_ + 1) return; // still being written
        last_.push_back(std::string(line.text, strnlen(line.text, sizeof line.text)));
        if (last_.size() > Saved::lines) last_.erase(last_.begin());
        console_.log("game: " + last_.back());
    }
}

void Session::logNumbers() {
    const Link& l = link();
    const auto us = [&](uint64_t cycles) { return std::to_string(cycles * 1000 / l.cyclesPerMs) + " us"; };
    console_.log("count: frames " + std::to_string(l.frames) + ", frame calls " + std::to_string(l.hooks[hookFrame].calls) + ", scripts " + std::to_string(l.hooks[hookScript].calls) + ", renders " +
                 std::to_string(l.hooks[hookRender].calls) + " (ours " + std::to_string(l.renders) + "), pad " + std::to_string(l.hooks[hookPad].calls) + ", law " + std::to_string(l.lawHook.calls) + ", hud found " +
                 std::to_string(l.hudFound) + " lost " + std::to_string(l.hudLost) + " built " + std::to_string(l.built) + ", longest turn " + us(l.worstTick) + ", longest drawing " +
                 us(l.worstRender));
}

// The pause menu and loading stop the game's scripts, and with them us. That is no failure, so it is waited out.
bool Session::waitFor(const char* step, int patience, const std::function<bool()>& isThere) {
    constexpr int poll = 50, hint = 6 * second;
    console_.log(std::string("step: ") + step);
    for (int waited = 0; waited < patience && isAlive(); waited += poll) {
        passLog();
        if (isThere()) return console_.log(std::string("step: ") + step + ": good, after " + std::to_string(waited) + " ms"), true;
        if (waited == hint) say("Loading. Go back into the game if it is paused.");
        console_.sleep(poll);
    }
    console_.log(std::string("step: ") + step + ": nothing");
    return false;
}

std::optional<Outcome> Session::climb() {
    constexpr int patience = 3 * minute;
    Link& l = link();
    const auto fail = [&](const std::string& why) -> std::optional<Outcome> {
        if (!isAlive()) return noteEnd(), Outcome::GameClosed;
        return giveUp(why);
    };
    const auto stage = [&](Stage s) { __atomic_store(&l.stage, &s, __ATOMIC_RELEASE); };

    // 1. Our code is only passed through. The first sign that it can run at all.
    const bool hasCall = game_.isCallFree && plant(hookFrame, Fact::FrameCall);
    if (!hasCall && !plant(hookScript, Fact::ScriptSlot)) return fail("no way to get a turn in the game");
    const auto passes = [&] { return get(l.hooks[hookFrame].calls) + get(l.hooks[hookScript].calls) > 20; };
    if (!waitFor("our code is passed through", patience, passes)) return fail("the game never came by");
    // 2. It counts frames.
    set(l.wish, Wish::Run);
    if (!waitFor("it counts frames", patience, [&] { return get(l.frames) > 30; })) return fail("no frames");
    // 3. It draws into the HUD.
    stage(Stage::Paint);
    if (!plant(hookRender, Fact::RenderSlot)) return fail("no way to draw");
    if (!waitFor("it draws", patience, [&] { return get(l.built) > 0 && get(l.renders) > 20; })) return fail("the HUD was not found");
    // 4. It reads the controller.
    if (!plant(hookPad, Fact::PadSlot)) return fail("no way to read the controller");
    stage(Stage::Pad);
    if (!waitFor("it reads the controller", patience, [&] { return get(l.padReads) > 20; })) return fail("the controller was not read");
    // 5. The menu.
    stage(Stage::Menu);
    const uint64_t frames = get(l.frames);
    if (!waitFor("the menu runs", patience, [&] { return get(l.frames) > frames + 30; })) return fail("the menu did not run");
    // 6. What the game tells its scripts about the police. Without it six stars are shown as five.
    if (!game_.isHidden && !plant(hookLaw, Fact::LawAnswer) && game_.at(Fact::LawAnswer)) console_.log("law answer: not as expected, not used");
    logNumbers();
    const size_t off = game_.missing.count();
    static constexpr const char* openings[] = {"R1 + D-pad Down opens.", "Tap D-pad Down twice to open.", "L1 + D-pad Down opens."};
    const int how = l.saved.option[18]; // option::opensWith
    say(std::string("Ready. ") + openings[how >= 0 && how < 3 ? how : 0] + (game_.isHidden ? " Nobody has reported yet how it goes on an official copy." : game_.version->isTried ? "" : " Nobody has tried it on this game version yet.") + (off ? " " + std::to_string(off) + " options are off." : ""));
    return std::nullopt;
}

Outcome Session::giveUp(const std::string& why) {
    say("Taken out again: " + why + ". See the log.");
    leave(Outcome::StepFailed);
    return Outcome::StepFailed;
}

void Session::keepLast() {
    Saved& s = link().saved;
    std::memset(s.lastLog, 0, sizeof s.lastLog);
    for (size_t i = 0; i < last_.size() && i < Saved::lines; i++) snprintf(s.lastLog[i], Saved::lineSize, "%s", last_[i].c_str());
}

// The game is gone, but our memory is still here and tells what was going on.
void Session::noteEnd() {
    Link& l = link();
    passLog();
    logNumbers();
    const uint32_t doing = get(l.doing), calling = get(l.calling);
    const std::string action(l.action, strnlen(l.action, sizeof l.action)), in = calling ? std::string(" in ") + nameOf(static_cast<Fact>(calling - 1)) : "";
    if (doing && doing - 1 < 8 * sizeof l.saved.blocked) l.saved.blocked[(doing - 1) / 32] |= 1u << (doing - 1) % 32;
    // Only what was at work in that very moment is sure. Everything else is said as what it is: the last thing before.
    std::string what = "game closed";
    if (doing == Link::doingAction) what = "C1 closed in \"" + action + "\"" + in;
    else if (doing) what = "C2 closed in power " + std::to_string(doing - 1) + in;
    else if (calling) what = "C3 closed" + in;
    else if (!action.empty() && get(l.frames) - l.actionFrame < 600) what = "C4 closed " + std::to_string((get(l.frames) - l.actionFrame) / 30) + " s after \"" + action + "\"";
    console_.log("end: " + what);
    if (what[0] == 'C') {
        snprintf(l.saved.problem[l.saved.problems % Saved::lines], Saved::lineSize, "%s", what.c_str());
        l.saved.problems++, l.saved.isNews = 1;
    }
    keepLast();
    l.savedTurn += 2;
    storeSaved(true);
}

Outcome Session::watch() {
    constexpr int poll = 50, numbersEvery = 10 * second;
    updater_.works();
    for (int time = 0;; time += poll) {
        passLog();
        storeSaved(false);
        updater_.turn(link());
        if (!isAlive()) return noteEnd(), Outcome::GameClosed;
        if (time && time % numbersEvery == 0 && (time <= minute || time % (10 * minute) == 0)) logNumbers();
        if (console_.wantsLeave() || get(link().askedLeave)) return leave(Outcome::Left);
        console_.sleep(poll);
    }
}

Outcome Session::leave(Outcome good) {
    constexpr int poll = 50, hint = 3 * second, patience = 2 * minute, quietFor = 500;
    Link& l = link();
    const uint32_t wanted = l.plantedBits;
    set(l.wish, Wish::Leave);
    console_.log("leave: asked the game's side to undo everything");
    // Without a single turn so far there is nothing to undo.
    const bool wasActive = get(l.frames) > 0;
    bool isUndone = false;
    for (int time = 0; wasActive && isAlive() && time < patience; time += poll) {
        isUndone = (get(l.left) & wanted) == wanted;
        if (isUndone) break;
        if (time == hint) say("Go back into the game so that everything can be undone.");
        console_.sleep(poll);
    }
    passLog();
    set(l.wish, Wish::Sleep);
    logNumbers();
    keepLast(), l.savedTurn += 2;
    if (isAlive()) storeSaved(true);
    const bool isBack = unplant();
    // Threads can still be in our code. It stays in memory for good, so this is only to say so.
    int quiet = 0;
    for (int time = 0; isAlive() && quiet < quietFor && time < 5 * second; time += poll) {
        console_.sleep(poll);
        const bool isEmpty = std::ranges::all_of(l.hooks, [&](const HookCell& h) { return get(h.inside) == 0; }) && get(l.lawHook.inside) == 0;
        quiet = isEmpty ? quiet + poll : 0;
    }
    console_.forgetLeave();
    if (!isAlive()) return Outcome::GameClosed;
    const bool isWhole = (isUndone || !wasActive) && isBack && quiet >= quietFor;
    say(isWhole ? "Everything was taken out. The game is as it was." : "Taken out, but not cleanly. Please close the game. See the log.");
    return isWhole ? good : Outcome::HalfLeft;
}

}
