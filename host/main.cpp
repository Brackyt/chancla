#include "ps5.h"
#include "session.h"

extern "C" const uint8_t chanclaGuest[], chanclaGuestEnd[];

int main() {
    chancla::Ps5 console("chancla");
    const chancla::Outcome outcome = chancla::Session(console, {chanclaGuest, chanclaGuestEnd}).run();
    if (outcome != chancla::Outcome::AlreadyRunning) console.log("end: " + std::to_string(static_cast<int>(outcome)));
    return 0;
}
