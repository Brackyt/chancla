// The network part of the loader alone, for test-update.sh.
//   get PORT ROOTS URL MOST MOVES PATIENCE   fetches from the pretended server on this computer
//   give PORT FILE                           gives a file to the pretended loader
//   chain ROOTS CHAIN NAME                   whether certificates that somebody saved would be accepted for this name. No network
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include "fetch.h"
#include "sha256.h"

static std::string all(const char* name) {
    std::ifstream file(name, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

int main(int count, char** word) {
    signal(SIGPIPE, SIG_IGN);
    static constexpr const char* names[] = {"good", "no network", "not safe", "clock", "refused", "cut", "list", "damaged", "no loader", "not started"};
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
