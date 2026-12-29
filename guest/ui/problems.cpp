#include "menu.h"

namespace chancla {

void problem(const char* code, const char* what, const char* why) {
    char text[Saved::lineSize], shown[96];
    Text(text) << code << ' ' << what << ": " << why;
    report("problem ", text);
    Text(shown) << code << ": " << tr(why);
    sayLonger(what, shown);
    Saved& s = saved();
    // The same thing again and again is one line.
    if (s.problems && __builtin_memcmp(s.problem[(s.problems - 1) % Saved::lines], text, static_cast<uint64_t>(length(text)) + 1) == 0) return;
    const Saving saving;
    Text(s.problem[s.problems % Saved::lines], Saved::lineSize) << text;
    s.problems++;
}

void tellProblem(int which, Text& out) {
    const Saved& s = saved();
    if (static_cast<uint32_t>(which) >= s.problems || which >= Saved::lines) return void(out << (which == 0 ? "No problems so far" : "-"));
    out << s.problem[(s.problems - 1 - static_cast<uint32_t>(which)) % Saved::lines];
}

void tellLastLog(int which, Text& out) {
    const char* const text = saved().lastLog[which];
    out << (*text ? text : "-");
}

void tellLog(int which, Text& out) {
    const Link& l = link();
    const uint32_t next = peek(l.lineNext), back = static_cast<uint32_t>(which) + 1;
    if (back > next) return void(out << "-");
    out << l.lines[(next - back) % Link::lineCount].text;
}

void tellNews() {
    Saved& s = saved();
    if (!s.isNews) return;
    const Saving saving;
    s.isNews = 0;
    char text[Saved::lineSize];
    Text t(text);
    tellProblem(0, t);
    report("last time: ", text);
    sayLonger("Last time", text);
}

}
