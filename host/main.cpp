#include "copies.h"
#include "online.h"
#include "session.h"

extern "C" const uint8_t chanclaGuest[], chanclaGuestEnd[];

// So that the file can be told from others, whatever its name is. copies.h looks for it.
__attribute__((used)) static const char mark[] = CHANCLA_MARK CHANCLA_BUILD ";";

int main() {
    chancla::Online console("chancla");
    const chancla::Outcome outcome = chancla::Session(console, {chanclaGuest, chanclaGuestEnd}).run();
    if (outcome != chancla::Outcome::AlreadyRunning) console.log("end: " + std::to_string(static_cast<int>(outcome)));
    return 0;
}
