// Finds the address of a name when the console's own way does not.
#pragma once
#include <netinet/in.h>

#include <atomic>
#include <string>
#include <vector>

namespace chancla {

// Asks these servers, one after the other. Once a lookup of the console failed, all later ones of the same program go to its second
// server only. For those who block addresses that is often one that does not exist.
bool askServers(const std::string& name, const std::vector<in_addr>& servers, in_addr& address, const std::atomic<bool>& stop, uint16_t port = 53);
// Those in the console's network settings.
std::vector<in_addr> configuredServers();

}
