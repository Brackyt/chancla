#include "image.h"

#include <cstring>

namespace chancla {

Image::Image(std::span<const uint8_t> file) {
    constexpr uint32_t magic = 0x31474956; // VIG1
    if (file.size() < sizeof head_) return;
    std::memcpy(&head_, file.data(), sizeof head_);
    const uint64_t moves = uint64_t{head_.moves} * 8;
    if (head_.magic != magic || file.size() != sizeof head_ + moves + head_.filled || head_.filled > head_.whole) return;
    moves_ = file.subspan(sizeof head_, moves);
    body_ = file.subspan(sizeof head_ + moves);
    isGood_ = head_.link + sizeof(Link) <= head_.filled;
}

void Image::place(uint8_t* here, uint64_t there) const {
    std::memcpy(here, body_.data(), body_.size());
    for (size_t i = 0; i < moves_.size(); i += 8) {
        uint32_t move[2];
        std::memcpy(move, &moves_[i], sizeof move);
        const uint64_t address = there + move[1];
        std::memcpy(here + move[0], &address, sizeof address);
    }
}

}
