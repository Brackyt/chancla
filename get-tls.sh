#!/bin/sh
# Fetches what Chancla needs to read from GitHub over HTTPS, into tls/: Mbed TLS, and the list of root certificates that Mozilla
# trusts. Both at one exact version, and compared with the checksums that their makers give. Takes a moment.
set -eu
cd "$(dirname "$0")"
TLS=mbedtls-3.6.8 TLS_SUM=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
ROOTS=cacert-2026-12-03.pem ROOTS_SUM=e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
curl -fsSL --retry 3 -o "$T/tls.tar.bz2" "https://github.com/Mbed-TLS/mbedtls/releases/download/$TLS/$TLS.tar.bz2"
curl -fsSL --retry 3 -o "$T/roots.pem" "https://curl.se/ca/$ROOTS"
printf '%s  %s\n%s  %s\n' $TLS_SUM "$T/tls.tar.bz2" $ROOTS_SUM "$T/roots.pem" | shasum -a 256 -c - >/dev/null || { echo "a checksum is wrong, nothing was taken"; exit 1; }
tar xjf "$T/tls.tar.bz2" -C "$T"
rm -rf tls; mkdir tls
mv "$T/$TLS/include" "$T/$TLS/library" "$T/$TLS/LICENSE" "$T/roots.pem" tls/
echo "tls/ has $TLS and $ROOTS"
