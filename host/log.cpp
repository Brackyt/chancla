// Chancla-log.elf: sends Chancla's own log, of now and of the time before, to the computer that asked for it. How to use it: README.md.
#include <vector>

#include "ps5.h"
#include "sendlog.h"

namespace {
__attribute__((used)) volatile const chancla::Target placeForTarget = {{'C', 'H', 'A', 'N', 'C', 'L', 'A', '-', 'D', 'U', 'M', 'P', '-', 'T', 'O', ':'}, {}, {}, {}};
}

int main() {
    chancla::Ps5 console("");
    chancla::Target target;
    for (size_t i = 0; i < sizeof target; i++) reinterpret_cast<uint8_t*>(&target)[i] = reinterpret_cast<const volatile uint8_t*>(&placeForTarget)[i];
    const int line = chancla::connectTo(target);
    if (line < 0) return console.notify("Chancla log: start it with tools/receive.py --log on your computer. Nothing was sent."), 1;
    const bool isSent = chancla::sendLogs(line, target.token, "/data/chancla/");
    shutdown(line, SHUT_WR), close(line);
    console.notify(isSent ? "Chancla log: sent." : "Chancla log: it could not be sent.");
    return !isSent;
}
