// PS5 Payload Manager keeps the files that people start on their console. When ours came from there, an update also has to change that
// file, or the old one is back the next evening. Everything goes through the manager's own web server on this console: it does the
// swap itself and keeps its records right. Its folders are never touched. How it works: PAYLOAD_API.md in its repository.
#pragma once
#include <string>
#include <vector>

#include "fetch.h"

namespace chancla {

// One file that the manager has.
struct Entry {
    std::string slot; // its name for it, such as local/chancla or repo/chancla@1a2b3c4d
    std::string base; // of a file that somebody uploaded: its name without a version. Empty: it came from a list of the manager
};
// Out of the path that the manager has for it. Nothing: it is not our menu, or cannot be changed this way.
std::optional<Entry> entryOf(const std::string& path);

// Whether another device is at the other end of a line, and not this console itself.
bool isFromDevice(int line);
// The manager's path of what it started last: right after our own start that is us. Empty: it does not run, or started something else.
std::string startedByManager(uint16_t port, Progress& progress);
// Other programs start the manager's files too. Empty: it has none of ours, or several, and nobody knows which one it was.
std::string onlyOneOfManager(uint16_t port, Progress& progress);

// Puts the new version in the place of that entry.
Fetched storeInManager(const std::string& path, const std::string& version, const std::vector<uint8_t>& file, uint16_t port, Progress& progress);

}
