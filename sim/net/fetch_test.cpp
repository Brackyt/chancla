// The network part of the loader alone, for test-update.sh.
//   get PORT ROOTS URL MOST MOVES PATIENCE   fetches from the pretended server on this computer
//   give PORT FILE                           gives a file to the pretended loader
//   from PORT                                where this came from: who is at the other end of its output, and what the manager says
//   store PORT PATH VERSION FILE             gives a file to the pretended Payload Manager
//   search PORT ROOT VERSION DONE                   looks for copies in a folder that stands for the console
//   replace VERSION FILE PATH...             puts a file in the place of others
//   name NAME PORT SERVER...                 asks these servers for an address
//   chain ROOTS CHAIN NAME                   whether certificates that somebody saved would be accepted for this name. No network
#include <arpa/inet.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include "fetch.h"
#include "names.h"
#include "place.h"
#include "sha256.h"

static std::string all(const char* name) {
    std::ifstream file(name, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

int main(int count, char** word) {
    signal(SIGPIPE, SIG_IGN);
    static constexpr const char* names[] = {"good", "no network", "not safe", "clock", "refused", "cut", "list", "damaged", "no loader", "not started", "not stored"};
    const std::string what = count > 1 ? word[1] : "";
    chancla::Fetched result;
    chancla::Progress progress;
    if (what == "get" && count == 8) {
        const std::string roots = all(word[3]);
                result = chancla::fetch({word[4], static_cast<size_t>(atol(word[5])), atoi(word[6]) != 0, atoi(word[7])},
                                {reinterpret_cast<const unsigned char*>(roots.c_str()), roots.size() + 1, static_cast<uint16_t>(atoi(word[2]))}, progress);
    } else if (what == "give" && count == 4) {
        const std::string file = all(word[3]);
        result = chancla::giveToLoader({file.begin(), file.end()}, static_cast<uint16_t>(atoi(word[2])), progress);
    } else if (what == "from" && count == 3) {
        const std::string path = chancla::startedByManager(static_cast<uint16_t>(atoi(word[2])), progress);
        return fprintf(stderr, "%s %s\n", chancla::isFromDevice(1) ? "device" : "here", path.c_str()), 0;
    } else if (what == "search" && count == 6) {
        static constexpr const char* origins[] = {"unknown", "manager", "folder", "device"};
        const auto found = chancla::search({}, word[4], static_cast<uint32_t>(atoi(word[5])), static_cast<uint16_t>(atoi(word[2])), progress, word[3]);
        printf("%s", origins[static_cast<int>(found.source.origin)]);
        for (const std::string& f : found.source.files) printf(" %s", f.c_str() + (f.find(word[3]) == 0 ? std::strlen(word[3]) : 0));
        return puts(""), 0;
    } else if (what == "replace" && count > 4) {
        const std::string file = all(word[3]);
        result = chancla::store({chancla::Origin::Folder, {word + 4, word + count}}, word[2], {file.begin(), file.end()}, 9, progress);
    } else if (what == "name" && count > 4) {
        std::vector<in_addr> servers;
        for (int i = 4; i < count; i++) servers.push_back({inet_addr(word[i])});
        in_addr address = {};
        const bool is = chancla::askServers(word[2], servers, address, progress.stop, static_cast<uint16_t>(atoi(word[3])));
        return puts(is ? inet_ntoa(address) : "nothing"), 0;
    } else if (what == "store" && count == 6) {
        const std::string file = all(word[5]);
        result = chancla::storeInManager(word[3], word[4], {file.begin(), file.end()}, static_cast<uint16_t>(atoi(word[2])), progress);
    } else if (what == "chain" && count == 5) {
        psa_crypto_init();
        mbedtls_x509_crt roots, chain;
        mbedtls_x509_crt_init(&roots), mbedtls_x509_crt_init(&chain);
        const std::string a = all(word[2]), b = all(word[3]);
        printf("%d roots, ", chancla::readCertificates(reinterpret_cast<const unsigned char*>(a.c_str()), a.size(), roots));
        chancla::readCertificates(reinterpret_cast<const unsigned char*>(b.c_str()), b.size(), chain);
        uint32_t flaws = 0;
        const int e = mbedtls_x509_crt_verify(&chain, &roots, nullptr, word[4], &flaws, nullptr, nullptr);
        mbedtls_x509_crt_free(&roots), mbedtls_x509_crt_free(&chain);
        return printf("%s: %s, flaws %x\n", word[4], e ? "NOT accepted" : "accepted", flaws), e != 0;
    } else {
        return puts("see the top of sim/net/fetch_test.cpp"), 2;
    }
    uint8_t sum[32];
    chancla::Sha256 of;
    of.add(result.body.data(), result.body.size()), of.end(sum);
    printf("%s | %s | %zu ", names[static_cast<int>(result.trouble)], result.detail.c_str(), result.body.size());
    for (const uint8_t b : sum) printf("%02x", b);
    puts("");
    return 0;
}
