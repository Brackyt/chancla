// What our code for the game takes from its own assembly, when it is built for this computer. Its Link lies in a room as
// large as the real image, at the same place in it, so that the real loader fills it as it does on the console.
#ifdef SIM_NATIVE
#include <ctime>

#include "link.h"

extern "C" {
alignas(16384) uint8_t chancla_room[CHANCLA_SIZE] = {1};
extern const unsigned chancla_size, chancla_at;
const unsigned chancla_size = CHANCLA_SIZE, chancla_at = CHANCLA_AT;
}
__asm__(".globl _chancla_link\n.set _chancla_link, _chancla_room + " CHANCLA_AT_TEXT "\n");

namespace chancla {
uint64_t cycles() { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
}
#endif
