#include "update.h"

#include <algorithm>
#include <cstring>

#include "place.h"
#include "session.h"
#include "sha256.h"

namespace chancla {

namespace {

constexpr char listAt[] = "https://raw.githubusercontent.com/Brackyt/chancla/main/payloads.json";
constexpr std::string_view filesAt = "https://github.com/Brackyt/chancla/releases/download/";
constexpr char keptName[] = "Chancla.elf", noteName[] = "update.note";
constexpr size_t listMost = 64 << 10, fileLeast = 64 << 10, fileMost = 32 << 20;
constexpr int second = 1000;

std::array<uint8_t, 32> sumOf(const std::vector<uint8_t>& file) {
    std::array<uint8_t, 32> sum;
    uint8_t out[32];
    Sha256 of;
    of.add(file.data(), file.size()), of.end(out);
    std::copy_n(out, 32, sum.begin());
    return sum;
}

// Somebody's own build with a name of another kind is never offered anything.
bool isNewerThanUs(const std::string& version) {
    const auto ours = Number::of(buildName);
    return ours && Number::of(version) > ours;
}

// A program for this console, and all of it is there.
bool isProgram(const std::vector<uint8_t>& file) {
    static constexpr uint8_t start[] = {0x7f, 'E', 'L', 'F', 2, 1, 1};
    if (file.size() < fileLeast || std::memcmp(file.data(), start, sizeof start) != 0) return false;
    uint16_t machine, each, count;
    uint64_t sections;
    std::memcpy(&machine, &file[18], 2), std::memcpy(&sections, &file[40], 8), std::memcpy(&each, &file[58], 2), std::memcpy(&count, &file[60], 2);
    return machine == 62 && sections <= file.size() && uint64_t{each} * count <= file.size() - sections;
}

// As much of JSON as the list needs. Everything is looked at, so that a list that broke off is not taken.
class Json {
public:
    explicit Json(std::string_view text) : text_(text) {}
    // Calls `found` with the way to each text in it, such as ".payloads.1.url".
    template <class Found> bool each(Found found) {
        const bool isGood = value("", 0, found);
        space();
        return isGood && at_ == text_.size();
    }

private:
    void space() { while (at_ < text_.size() && std::strchr(" \t\r\n", text_[at_]) && text_[at_]) at_++; }
    bool take(char c) { return space(), at_ < text_.size() && text_[at_] == c && ++at_; }
    bool string(std::string& to) {
        if (!take('"')) return false;
        for (to.clear(); at_ < text_.size(); at_++) {
            char c = text_[at_];
            if (c == '"') return at_++, true;
            if (static_cast<unsigned char>(c) < ' ') return false;
            if (c == '\\') {
                if (++at_ == text_.size()) return false;
                c = text_[at_];
                if (c == 'u') { // none of our texts has one
                    for (int i = 0; i < 4; i++)
                        if (++at_ == text_.size() || !isxdigit(static_cast<unsigned char>(text_[at_]))) return false;
                    c = '?';
                } else if (!std::strchr("\"\\/bfnrt", c)) return false;
                else if (std::strchr("bfnrt", c)) c = ' ';
            }
            to += c;
        }
        return false;
    }
    template <class Found> bool value(const std::string& way, int deep, Found& found) {
        if (deep > 8) return false;
        space();
        if (at_ == text_.size()) return false;
        const char first = text_[at_];
        std::string s;
        if (first == '"') return string(s) && (found(way, s), true);
        if (first == '{' || first == '[') {
            const bool isList = first == '[';
            const char last = isList ? ']' : '}';
            at_++;
            if (take(last)) return true;
            for (int i = 0;; i++) {
                if (isList) s = std::to_string(i);
                else if (!string(s) || !take(':')) return false;
                if (!value(way + "." + s, deep + 1, found)) return false;
                if (take(last)) return true;
                if (!take(',')) return false;
            }
        }
        const size_t from = at_;
        while (at_ < text_.size() && (isalnum(static_cast<unsigned char>(text_[at_])) || std::strchr("+-.", text_[at_])) && text_[at_]) at_++;
        return at_ > from;
    }
    std::string_view text_;
    size_t at_ = 0;
};

}

std::optional<Number> Number::of(std::string_view text) {
    Number n;
    if (text.starts_with('v')) text.remove_prefix(1);
    const auto number = [&](uint32_t& to) {
        size_t digits = 0;
        for (to = 0; digits < text.size() && text[digits] >= '0' && text[digits] <= '9'; digits++) to = to * 10 + static_cast<uint32_t>(text[digits] - '0');
        text.remove_prefix(digits);
        return digits > 0 && digits < 7;
    };
    for (int i = 0; i < 3; i++) {
        if (i && !text.starts_with('.')) return std::nullopt;
        if (i) text.remove_prefix(1);
        if (!number(n.part[static_cast<size_t>(i)])) return std::nullopt;
    }
    constexpr std::string_view test = " test ";
    n.part[3] = UINT32_MAX;
    if (text.empty()) return n;
    if (!text.starts_with(test)) return std::nullopt;
    text.remove_prefix(test.size());
    return number(n.part[3]) && text.empty() ? std::optional(n) : std::nullopt;
}

std::optional<Release> readList(std::string_view text) {
    struct Entry { std::string id, version, url, sum; };
    std::vector<Entry> entries;
    const bool isWhole = Json(text).each([&](const std::string& way, const std::string& s) {
        constexpr std::string_view start = ".payloads.";
        const size_t dot = way.find('.', start.size());
        if (!way.starts_with(start) || dot == std::string::npos) return;
        const auto i = static_cast<size_t>(atoi(way.c_str() + start.size()));
        if (i >= 100) return;
        if (entries.size() <= i) entries.resize(i + 1);
        const std::string_view name = std::string_view(way).substr(dot + 1);
        if (name == "id") entries[i].id = s;
        if (name == "version") entries[i].version = s;
        if (name == "url") entries[i].url = s;
        if (name == "checksum") entries[i].sum = s;
    });
    const auto ours = std::ranges::find(entries, "chancla", &Entry::id);
    if (!isWhole || ours == entries.end() || !Number::of(ours->version)) return std::nullopt;
    Release r;
    r.version = ours->version.substr(ours->version[0] == 'v');
    r.url = ours->url;
    // Only the files of our own releases, also if the list should ever say something else.
    const auto isPlain = [](char c) { return isalnum(static_cast<unsigned char>(c)) || std::strchr("-._/", c); };
    if (r.version.size() >= sizeof Link::updateVersion || !r.url.starts_with(filesAt) || r.url.size() > 300 || r.url.find("..") != std::string::npos || !std::ranges::all_of(r.url.substr(8), isPlain)) return std::nullopt;
    if (ours->sum.size() != 64) return std::nullopt;
    for (size_t i = 0; i < 64; i++) {
        const char c = static_cast<char>(tolower(static_cast<unsigned char>(ours->sum[i])));
        if (!isxdigit(static_cast<unsigned char>(c))) return std::nullopt;
        r.sum[i / 2] = static_cast<uint8_t>(r.sum[i / 2] << 4 | (c <= '9' ? c - '0' : c - 'a' + 10));
    }
    return r;
}

std::optional<Updater::Note> Updater::note() {
    const auto file = console_.readFile(noteName, sizeof(Note) + 1);
    Note n;
    if (file.size() != sizeof n) return std::nullopt;
    std::memcpy(&n, file.data(), sizeof n);
    n.version[sizeof n.version - 1] = n.from[sizeof n.from - 1] = n.path[sizeof n.path - 1] = 0;
    return n.magic == Note::goodMagic && Number::of(n.version) ? std::optional(n) : std::nullopt;
}
void Updater::write(const Note& n) {
    if (!console_.writeFile(noteName, &n, sizeof n)) console_.log("update: the note could not be written");
}
void Updater::forget() { console_.removeFile(noteName), console_.removeFile(keptName); }

std::vector<uint8_t> Updater::keptFile(const std::array<uint8_t, 32>& sum) {
    auto file = console_.readFile(keptName, fileMost + 1);
    if (file.size() > fileMost || !isProgram(file) || sumOf(file) != sum) file.clear();
    return file;
}

void Updater::addUs(Note& n) const {
    snprintf(n.from, sizeof n.from, "%s", buildName);
    n.origin = told_.origin;
    snprintf(n.path, sizeof n.path, "%s", told_.files.empty() ? "" : told_.files[0].c_str());
}

// The file that somebody starts stays the older one when it cannot be replaced, as one that is sent from a computer each time. So it
// makes room for the newer one: only for one that already ran well here, and only until that fails twice in a row. Then the older one
// is what runs again.
bool Updater::handOver() {
    auto n = note();
    if (!n || !isNewerThanUs(n->version)) return false;
    const std::string name = n->version;
    if (!n->isGood) return console_.log("update: " + name + " is here, but it was never ready in the game"), false;
    if (n->starts >= mostStarts) {
        console_.log("update: " + name + " did not get ready the last times");
        console_.notify("Chancla: " + name + " did not get ready the last times. This is " + buildName + ".");
        return false;
    }
    const auto file = keptFile(n->sum);
    if (file.empty()) return console_.log("update: the file of " + name + " is not whole, it is thrown away"), forget(), false;
    console_.log("update: " + name + " is here, it takes over");
    console_.notify("Chancla: starting " + name + ", your newest version. To stay with " + buildName + ", start its file once more while that one runs.");
    addUs(*n), n->starts++, write(*n);
    console_.startGiving(file);
    std::optional<Fetched> answer;
    for (int waited = 0; waited < 30 * second; waited += 100) {
        console_.sleep(100);
        if (console_.wantsLeave()) return true;
        if (!answer && (answer = console_.fetched())) {
            console_.log("update: the loader: " + answer->detail);
            if (answer->trouble == Trouble::None) continue;
            if (answer->trouble == Trouble::NoLoader) n->starts--, write(*n); // not its fault
            break;
        }
    }
    console_.log("update: it does not come, so this one goes on");
    return false;
}

void Updater::isWanted() {
    const auto n = note();
    if (!n || !isNewerThanUs(n->version) || !n->isGood || n->starts) return; // the newer one was not there yet: somebody was only impatient
    console_.log("update: this older one was started while the newer one was running, so it is the one that is wanted");
    forget();
}

std::optional<Updater::Note> Updater::ownNote() {
    auto n = note();
    return n && Number::of(n->version) == Number::of(buildName) ? n : std::nullopt;
}

// A start counts as failed from the moment it goes into the game until the menu is ready. Somebody who never starts the game, or
// switches the console off before, is no reason to go back to the old one.
void Updater::begins() {
    auto n = ownNote();
    if (!n) return;
    if (!n->starts) return console_.log("update: this version is what is started now, nothing else is needed"), forget();
    starts_ = n->starts--;
    write(*n);
}
void Updater::goesIn() {
    auto n = starts_ ? ownNote() : std::nullopt;
    if (!n) return;
    n->starts = starts_;
    write(*n);
}
void Updater::works() {
    readyAt_ = console_.nowMs();
    auto n = ownNote();
    if (!n) {
        if ((n = note()) && Number::of(n->version) < Number::of(buildName)) console_.log("update: the file of " + std::string(n->version) + " is not needed any more"), forget();
        return;
    }
    n->isGood = 1, n->starts = 0;
    write(*n);
    source_ = {n->origin, {}};
    if (*n->path) source_.files.push_back(n->path);
    console_.log("update: it worked. Now the file of " + std::string(n->from));
    step_ = Step::Find;
    console_.startSearching(source_, n->from, n->done);
}

// The new one tells what became of the older file, and what is left to do.
void Updater::isPlaced(const Fetched& stored) {
    step_ = Step::Idle;
    console_.log("update: in its place: " + stored.detail);
    const bool isReplaced = stored.trouble == Trouble::None && source_.origin != Origin::Device, isManager = source_.origin == Origin::Manager;
    const std::string start = std::string("Chancla is ") + buildName + " now.", page = "github.com/Brackyt/chancla", stays = std::string(" Until then the old file starts ") + buildName + " by itself.";
    if (auto n = ownNote(); n && isReplaced) n->done |= bitOf(source_.origin), write(*n);
    if (isReplaced) console_.notify(start + (isManager ? " Payload Manager has it too, in place of the old file." : " It took the place of the old file: " + stored.detail + "."));
    else if (source_.origin == Origin::Device) console_.notify(start + " You sent the old file from another device: get the new one there too, at " + page + "." + stays);
    else if (!source_.files.empty()) console_.notify(start + (isManager ? " Payload Manager still has the old file: " : " The old file is still there: ") + stored.detail + "." + stays);
    else console_.notify(start + " The file that you start is still the old one. Replace it with the new one from " + page + " or /data/chancla/" + keptName + "." + stays);
}

void Updater::state(Link& l, Update to) { __atomic_store(&l.update, &to, __ATOMIC_RELEASE); }

void Updater::fail(Link& l, Trouble trouble, const std::string& why) {
    step_ = Step::Idle;
    console_.log("update: " + why);
    // Nobody asked for the look at the start, so nobody hears that it did not work.
    if (!isByHand_) return state(l, Update::Unknown);
    l.trouble = trouble;
    state(l, Update::Failed);
}

void Updater::look(Link& l) {
    step_ = Step::List;
    state(l, Update::Looking);
    console_.startFetching({listAt, listMost, false, 30 * second});
}

void Updater::haveList(Link& l, const Fetched& answer) {
    step_ = Step::Idle;
    if (answer.trouble != Trouble::None) return fail(l, answer.trouble, answer.detail);
    const auto release = readList({reinterpret_cast<const char*>(answer.body.data()), answer.body.size()});
    if (!release) return fail(l, Trouble::List, "the list makes no sense, " + std::to_string(answer.body.size()) + " bytes");
    release_ = release;
    const bool isNewer = isNewerThanUs(release_->version);
    console_.log("update: the newest is " + release_->version + ", this is " + buildName);
    std::memset(l.updateVersion, 0, sizeof l.updateVersion);
    if (isNewer) std::memcpy(l.updateVersion, release_->version.data(), release_->version.size());
    if (!isNewer) return state(l, Update::Newest);
    step_ = Step::Search; // so that it can be told what the update will do
    console_.startSearching(source_, buildName, 0);
}

void Updater::get(Link& l) {
    if (!release_ || !isNewerThanUs(release_->version)) return;
    isByHand_ = true;
    l.updatePart = 0;
    if (auto file = keptFile(release_->sum); !file.empty()) return console_.log("update: the file is here already"), haveFile(l, std::move(file), false);
    step_ = Step::File;
    state(l, Update::Getting);
    console_.log("update: getting " + release_->url);
    console_.startFetching({release_->url, fileMost, true, 300 * second});
}

void Updater::haveFile(Link& l, std::vector<uint8_t> file, bool isNew) {
    if (sumOf(file) != release_->sum || !isProgram(file)) return fail(l, Trouble::Damaged, "the file is not the one of the list, " + std::to_string(file.size()) + " bytes. It was not kept");
    console_.log("update: " + std::to_string(file.size()) + " bytes, the checksum is right");
    Note n = {};
    n.magic = Note::goodMagic, n.sum = release_->sum, n.starts = 1;
    snprintf(n.version, sizeof n.version, "%s", release_->version.c_str());
    addUs(n);
    // The old note goes before the old file, and the new one comes after the new file: a note is never about another file.
    if (isNew) forget();
    if (!isNew || console_.writeFile(keptName, file.data(), file.size())) {
        write(n);
    } else {
        console_.log("update: the file could not be kept");
        console_.notify("Chancla: there is no room for " + release_->version + " on this console. It starts now, but the file that you start stays the old one.");
    }
    console_.forgetLeave();
    step_ = Step::Loader, startedAt_ = console_.nowMs();
    state(l, Update::Starting);
    console_.startGiving(std::move(file));
}

void Updater::turn(Link& l) {
    constexpr uint64_t calm = 5 * second, toCome = 30 * second;
    __atomic_store_n(reinterpret_cast<uint32_t*>(&l.updateOrigin), static_cast<uint32_t>(source_.origin), __ATOMIC_RELEASE);
    // While the older file is replaced a wish waits for its turn.
    const bool isBusy = step_ == Step::Find || step_ == Step::Place;
    if (isBusy && __atomic_load_n(reinterpret_cast<uint32_t*>(&l.updateWish), __ATOMIC_ACQUIRE) == static_cast<uint32_t>(UpdateWish::Look)) state(l, Update::Looking);
    const auto wish = isBusy ? UpdateWish::None : static_cast<UpdateWish>(__atomic_exchange_n(reinterpret_cast<uint32_t*>(&l.updateWish), 0u, __ATOMIC_ACQ_REL));
    switch (step_) {
    case Step::Idle:
        if (wish == UpdateWish::Get) return get(l);
        if (wish == UpdateWish::Look) return isByHand_ = hasLooked_ = true, look(l);
        if (hasLooked_ || console_.nowMs() - readyAt_ < calm) return;
        hasLooked_ = true;
        if (!l.saved.isUpdateLookOff && Number::of(buildName)) look(l);
        return;
    case Step::List:
        if (wish == UpdateWish::Look) isByHand_ = true;
        if (const auto answer = console_.fetched()) haveList(l, *answer);
        return;
    case Step::Search:
        if (const auto answer = console_.fetched()) {
            console_.log("update: this file: " + answer->detail);
            source_ = answer->source, step_ = Step::Idle;
            state(l, Update::Found);
        }
        return;
    case Step::File:
        l.updatePart = static_cast<uint32_t>(std::clamp(console_.fetchedPart(), 0, 100));
        if (auto answer = console_.fetched()) answer->trouble == Trouble::None ? haveFile(l, std::move(answer->body), true) : fail(l, answer->trouble, answer->detail);
        return;
    case Step::Find:
        if (const auto answer = console_.fetched()) {
            console_.log("update: the older file: " + answer->detail);
            const auto n = ownNote();
            source_ = answer->source;
            auto file = n && !source_.files.empty() ? keptFile(n->sum) : std::vector<uint8_t>();
            if (file.empty()) return isPlaced({Trouble::NotStored, source_.files.empty() ? "nothing to replace" : "the new file is gone"});
            step_ = Step::Place;
            console_.startStoring(source_, buildName, std::move(file));
        }
        return;
    case Step::Place:
        if (const auto stored = console_.fetched()) isPlaced(*stored);
        return;
    case Step::Loader:
        if (const auto answer = console_.fetched()) {
            console_.log("update: the loader: " + answer->detail);
            if (answer->trouble != Trouble::None) return fail(l, answer->trouble, "it was not started");
            step_ = Step::Changing;
        }
        [[fallthrough]];
    case Step::Changing: // it asks us to leave, as every file does that is started while we run
        if (console_.nowMs() - startedAt_ > toCome) fail(l, Trouble::NotStarted, "the new one does not come");
    }
}

}
