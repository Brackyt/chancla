// One file from the internet, over HTTPS, with the certificate of who answers checked. Waits until it is over, so it belongs on
// a thread of its own. It sends the address of the file and the name "Chancla", and nothing else.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <optional>
#include <string>
#include <vector>

#include "link.h"

struct mbedtls_x509_crt;

namespace chancla {

struct Wanted {
    std::string url;
    size_t most = 0;      // larger than this is not taken
    bool mayMove = false; // the answer may be that it is at another place
    int patience = 0;     // in ms, for all of it
};

struct Source {
    Origin origin = Origin::Unknown;
    std::vector<std::string> files; // for the manager: its path for the file. Else: copies of it that were found
};

struct Fetched {
    Trouble trouble = Trouble::None;
    std::string detail; // for the log
    std::vector<uint8_t> body = {};
    Source source = {}; // of a search
};

// Who is trusted, and a way for tests: with a port, every name is looked for on this computer, there.
struct Trust {
    const unsigned char* roots; // as text, with a zero at the end
    size_t size;
    uint16_t testPort = 0;
};

int readCertificates(const unsigned char* text, size_t size, mbedtls_x509_crt& to); // how many there are

struct Progress {
    std::atomic<int> percent{0};
    std::atomic<bool> stop{false}; // nobody wants it any more
};

Fetched fetch(const Wanted& wanted, const Trust& trust, Progress& progress);

// Asks a web server on this console itself, without TLS. Nothing leaves the console.
struct Said {
    int status = 0; // 0: no answer
    std::string body, detail;
};
Said askHere(uint16_t port, const char* method, const std::string& path, const std::vector<uint8_t>* body, int patience, Progress& progress);

// Gives a file to the program of this console that starts such files. What it says when it does not like it, or why it could
// not be given.
Fetched giveToLoader(const std::vector<uint8_t>& file, uint16_t port, Progress& progress);

}
