// A newer Chancla: the loader looks for it and gets it, this tells about it and hands on what the player wants.
#include "look.h"
#include "menu.h"
#include "parts.h"

namespace chancla {

namespace {

bool isAsked; // the player wanted to know, so also "nothing newer" is an answer

// What the popup shows right now. It asks once at each start, and stays while the update that was chosen in it is on its way.
PopupKind shown = PopupKind::None;
bool isWaiting; // there is something to ask, as soon as the menu is closed
uint64_t shownAt, holdSince;
uint32_t letGo; // its buttons, once each of them was up. A thumb that is on one already still means the game
float openness;
constexpr uint64_t toHold = 700;
PopupKind painted = PopupKind::None; // also while it goes away
int whyNot;

void showPopup(PopupKind kind) { shown = painted = kind, shownAt = nowMs(), holdSince = 0, letGo = 0; }
void hidePopup() { shown = PopupKind::None, holdSince = 0; }

struct Why { const char* code; const char* text; };
constexpr Why whys[] = {
    {"U0", "it did not work"},
    {"U1", "no connection to GitHub. This version stays"},
    {"U2", "the connection is not safe, nothing was taken"},
    {"U3", "the date of the console is wrong. Set it, then try again"},
    {"U4", "GitHub did not give it. Try again later"},
    {"U5", "the download broke off. This version stays"},
    {"U6", "the list of versions cannot be read. Try again later"},
    {"U7", "not the released file. It was thrown away"},
    {"U8", "no ELF loader answers on this console (port 9021)"},
    {"U9", "the new one did not start. This version stays"},
};
static_assert(size(whys) == static_cast<int>(Trouble::NotStarted) + 1 /* NotStored is only said by the loader */);

// In the order of Origin: short for the page, and as a sentence for the popup.
constexpr const char* const origins[] = {"not known", "Payload Manager", "a folder", "another device"};
constexpr const char* const wheres[] = {"The file that you start yourself stays the old one", "Your file in Payload Manager is replaced too", "The file that you start is replaced too",
                                        "You sent it from another device: update the file there too"};
int origin() { const auto o = static_cast<int>(peek(link().updateOrigin)); return o < size(origins) ? o : 0; }

Update state() { return peek(link().update); }
void want(UpdateWish wish) { isAsked = true, isWaiting = false, post(link().updateWish, wish); }

}

bool update::isThere() {
    const Update s = state();
    return link().updateVersion[0] && (s == Update::Found || s == Update::Failed);
}
void update::look() { want(UpdateWish::Look); }
void update::get() {
    say("Update", "stay in the game until it is ready");
    want(UpdateWish::Get);
}
void update::tell(int, Text& out) {
    if (isThere()) out << link().updateVersion;
}
void update::tellNewest(int, Text& out) {
    switch (state()) {
    case Update::Unknown: out << "not looked yet"; break;
    case Update::Looking: out << "looking"; break;
    case Update::Newest: out << "you have it"; break;
    default: out << (link().updateVersion[0] ? link().updateVersion : "not known"); break;
    }
}
void update::tellOrigin(int, Text& out) { out << origins[origin()]; }
void update::tellPart(int, Text& out) {
    if (state() == Update::Getting) out << peek(link().updatePart) << " %";
    if (state() == Update::Starting) out << "starting";
}

void update::frame() {
    static Update before = Update::Unknown;
    const Update now = state();
    if (now == Update::Getting && shown == PopupKind::None) {
        char part[8];
        Text(part) << peek(link().updatePart) << " %";
        showScore("Update", part);
    }
    if (now == before) return;
    before = now;
    char text[96];
    switch (now) {
    case Update::Found:
        if (!isAsked) {
            isWaiting = true;
            break;
        }
        Text(text) << link().build << " > " << link().updateVersion;
        sayLonger("New version", text);
        break;
    case Update::Newest:
        if (isAsked) say("Update", "you have the newest version");
        break;
    case Update::Starting:
        if (shown == PopupKind::None) sayLonger("Update", "it is here and starts. Stay in the game");
        else showPopup(PopupKind::Starting);
        break;
    case Update::Failed: {
        const auto which = static_cast<int>(link().trouble);
        whyNot = which > 0 && which < size(whys) ? which : 0;
        problem(whys[whyNot].code, "Update", whys[whyNot].text);
        if (shown != PopupKind::None) sayNothing(), showPopup(PopupKind::Failed);
        break;
    }
    default: return;
    }
    isAsked = false;
}

// Right is held for yes: these two are not in use while somebody runs, fights or drives by, and a short press is not enough. With R1
// they are quick buttons. While the update loads there is no button at all, and after a moment only its number is left.
uint32_t update::popup(bool mayCome, uint32_t fresh, uint32_t held, uint64_t now) {
    constexpr uint64_t toSee = 600, patience = 30000, toLoad = 8000;
    constexpr uint32_t yes = button::right, no = button::left;
    if (!mayCome) return hidePopup(), 0;
    if (shown == PopupKind::None && isWaiting && state() == Update::Found) isWaiting = false, showPopup(PopupKind::Ask);
    if (shown == PopupKind::None || now - shownAt < toSee) return 0;
    if (shown == PopupKind::Getting || shown == PopupKind::Starting) {
        if (shown == PopupKind::Getting && now - shownAt > toLoad) hidePopup();
        return 0;
    }
    if (held & button::r1) return holdSince = 0, 0;
    letGo |= (yes | no) & ~held;
    const uint32_t its = letGo;
    fresh &= its;
    if (fresh & yes) holdSince = now;
    if (!(held & yes)) holdSince = 0;
    if (holdSince && now - holdSince > toHold) {
        want(UpdateWish::Get), showPopup(PopupKind::Getting);
    } else if (fresh & no || (now - shownAt > patience && !holdSince)) {
        if (shown == PopupKind::Ask) sayLonger("Update", "it stays in Settings, Updates");
        hidePopup();
    }
    return its;
}

void update::paint(Sheet& sheet, float seconds) {
    const float to = shown == PopupKind::None ? 0 : 1, next = openness + (to - openness) * clamp(seconds * 14, 0, 1);
    openness = size(next - to) < 0.01f ? to : next;
    if (openness <= 0) return;
    const float hold = holdSince ? clamp(static_cast<float>(nowMs() - holdSince) / static_cast<float>(toHold), 0, 1) : 0;
    paintPopup({painted, openness, hold, static_cast<float>(peek(link().updatePart)) / 100, link().build, link().updateVersion, wheres[origin()], whys[whyNot].code, whys[whyNot].text}, sheet);
}

}
