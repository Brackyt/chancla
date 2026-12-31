// Chancla-dump.elf: sends the running game's own image to the computer that asked for it. How to use it: README.md.
#include "dumper.h"
#include "ps5.h"
#include "target.h"

namespace {
__attribute__((used)) volatile const chancla::Target placeForTarget = {{'C', 'H', 'A', 'N', 'C', 'L', 'A', '-', 'D', 'U', 'M', 'P', '-', 'T', 'O', ':'}, {}, {}, {}};
}

int main() {
    chancla::Ps5 console(""); // without a name it writes nothing to the disk
    chancla::Target target;
    for (size_t i = 0; i < sizeof target; i++) reinterpret_cast<uint8_t*>(&target)[i] = reinterpret_cast<const volatile uint8_t*>(&placeForTarget)[i];
    const int line = chancla::connectTo(target);
    if (line < 0) return console.notify("Chancla dump: start it with tools/receive.py on your computer. Nothing was sent."), 1;
    console.notify("Chancla dump: reading the game. This takes a minute, nothing is changed.");
    const std::string why = chancla::Dumper(console).run(target.token, [&](const void* bytes, size_t size) { return chancla::sendAll(line, bytes, size); });
    shutdown(line, SHUT_WR), close(line);
    console.notify(why.empty() ? "Chancla dump: done." : "Chancla dump: " + why + ".");
    return !why.empty();
}
