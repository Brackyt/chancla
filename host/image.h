// Our code for the game, as tools/pack.py packed it.
#pragma once
#include <stdint.h>

#include <span>

#include "link.h"

namespace chancla {

class Image {
public:
    explicit Image(std::span<const uint8_t> file);

    bool isGood() const { return isGood_; }
    uint32_t codeSize() const { return head_.code; } // whole pages, never changes
    uint32_t size() const { return head_.whole; }
    uint32_t linkAt() const { return head_.link; }
    uint32_t entryAt(HookId hook) const { return head_.entry[hook]; }
    // Writes everything to `here`, so that it works when the game has it at `there`.
    void place(uint8_t* here, uint64_t there) const;

private:
    struct Head {
        uint32_t magic, code, filled, whole, link, entry[hookCount], moves;
    } head_ = {};
    std::span<const uint8_t> moves_, body_;
    bool isGood_ = false;
};

}
