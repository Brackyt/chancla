// The file that was started: where it is, and the new one in its place.
#pragma once
#include "manager.h"

namespace chancla {

constexpr uint32_t bitOf(Origin origin) { return 1u << static_cast<uint32_t>(origin); }

// Where the file of this version is. Goes on from what could be told at its start. `done` has a bit for each Origin where one was
// replaced before, and yet the old one came again: it is another one.
Fetched search(const Source& from, const std::string& version, uint32_t done, uint16_t managerPort, Progress& progress, const std::string& root = "");
Fetched store(const Source& source, const std::string& version, const std::vector<uint8_t>& file, uint16_t managerPort, Progress& progress);

}
