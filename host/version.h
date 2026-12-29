#pragma once
#include <stdint.h>

#include "facts.h"

namespace chancla {

enum class Kind : uint8_t { Call, Slot, Import, Routine, Datum, Native, Number };

struct FactRow {
    Kind kind;
    bool isCore;
    uint64_t address; // 0: not known in this version
    uint64_t extra;   // Call: the routine that it calls. Slot: the routine in it. Import: the jump that uses it. Native: its id
};

struct Version {
    const char* name;
    const char* titles[8];
    uint64_t image;    // the addresses are for this place
    uint64_t codeSize; // differs in every version, and can be seen without reading any code
    uint64_t room;     // unused bytes at the end of the code
    bool isTried;      // somebody ran the menu on a real console with it
    FactRow rows[factCount];

    uint64_t live(uint64_t address, uint64_t base) const { return address ? address - image + base : 0; }
    uint64_t live(const FactRow& row, uint64_t base) const { return row.kind == Kind::Number ? row.address : live(row.address, base); }
};

}
