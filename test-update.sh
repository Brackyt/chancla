#!/bin/sh
# What the loader does to get an update, against a pretended GitHub and a pretended loader on this computer: real TLS, real
# certificates of our own, and everything that can go wrong on the way. Needs get-tls.sh once, and openssl@3 from Homebrew: the
# openssl of macOS cannot make certificates of another day. Uses no internet.
set -eu
cd "$(dirname "$0")"
[ -d tls ] || { echo "first: sh get-tls.sh"; exit 1; }
mkdir -p build/gen build/tls-native
[ -f build/gen/facts.h ] || python3 tools/facts.py facts build/gen
TLS='-Ihost -Itls/include -Itls/library -DMBEDTLS_CONFIG_FILE="tls_config.h"'
[ -f build/tls-native/ssl_tls.o ] && [ build/tls-native/ssl_tls.o -nt host/tls_config.h ] || {
  rm -f build/tls-native/*; ls tls/library/*.c | xargs -P 8 -I{} sh -c 'cc -O2 '"$(echo "$TLS" | sed 's/"/\\"/g')"' -c "$1" -o "build/tls-native/$(basename "$1" .c).o"' _ {}; }
c++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -Werror $TLS -Ibuild/gen -Ishared sim/net/fetch_test.cpp host/fetch.cpp host/sha256.cpp build/tls-native/*.o -o build/fetch-test
SSL=${OPENSSL:-$(brew --prefix openssl@3)/bin/openssl}
T=$(mktemp -d); S=; trap '[ -z "$S" ] || { kill $S; wait $S; } 2>/dev/null || true; rm -rf "$T"' EXIT

openssl() { "$SSL" "$@"; }
# Our own certificates: an authority that is trusted here, one that is not, and what each of them signed.
authority() { openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-384 -nodes -keyout "$T/$1.key" -out "$T/$1.pem" -days 3650 -subj "/CN=$1" -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign 2>/dev/null; }
signed() { # name, authority, names it is good for, first day, last day
  openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$T/$1.key" -out "$T/$1.csr" -subj "/CN=$1" 2>/dev/null
  printf 'subjectAltName=%s\n' "$3" > "$T/$1.ext"
  openssl x509 -req -in "$T/$1.csr" -CA "$T/$2.pem" -CAkey "$T/$2.key" -set_serial 7 -extfile "$T/$1.ext" -not_before "$4" -not_after "$5" -out "$T/$1.pem" 2>/dev/null
}
authority trusted; authority unknown
signed good trusted "DNS:github.com,DNS:*.githubusercontent.com,DNS:old.test" 20200101000000Z 20450101000000Z
signed expired trusted "DNS:expired.test" 20200101000000Z 20210101000000Z
signed future trusted "DNS:future.test" 20440101000000Z 20450101000000Z
signed stranger unknown "DNS:stranger.test" 20200101000000Z 20450101000000Z
authority self
cat "$T/trusted.pem" > "$T/roots"
python3 -I sim/net/fake_github.py "$T" & S=$!
for i in $(seq 100); do [ -f "$T/ports" ] && break; sleep 0.1; done
read -r WEB LOADER < "$T/ports"

FILE=$(python3 -I -c 'import hashlib; print("3000000 "+hashlib.sha256(bytes((i*7+i//251)%256 for i in range(3000000))).hexdigest())')
n=0; bad=0
get() { # what has to come out, address, most, whether it may be sent elsewhere, patience
  n=$((n+1)); said=$(build/fetch-test get "$WEB" "$T/roots" "$2" "${3:-5000000}" "${4:-1}" "${5:-20000}" 2>&1) || true
  case $said in $1) ;; *) bad=1; echo "NOT OK: $2: $said"; echo "   wanted: $1" ;; esac
}
R=https://raw.githubusercontent.com G=https://github.com
get "good | raw.githubusercontent.com: 19 bytes | 19 *" $R/list
get "good | release-assets.githubusercontent.com: 3000000 bytes | $FILE" $G/release
get "good | *| $FILE" $R/pieces
get "good | *| $FILE" $R/no-length
get "good | *| $FILE" https://old.test/github-production
get "clock | *" https://expired.test/list
get "clock | *" https://future.test/list
get "not safe | *" https://stranger.test/list
get "not safe | *" https://self.test/list
get "not safe | *" https://other.test/list
get "cut | *1000000 bytes of 3000000 *" $R/cut
get "cut | *" $R/pieces-cut
get "cut | *" $R/pieces-wrong
get "cut | *" $R/stalls 5000000 1 1500
get "refused | *larger*" $R/large
get "refused | *larger*" $R/endless
get "refused | *larger*" $R/pieces 100000
get "refused | *" $R/wrong-length
get "refused | *one place to the next*" $R/circle
get "refused | *not an address*" $R/to-plain
get "refused | *answer 302*" $G/release 5000000 0
get "cut | *head*" $R/endless-head
get "refused | *not HTTP*" $R/not-http
get "refused | *answer 511*" $R/login
get "refused | *answer 404*" $R/nothing-here
get "refused | *not an address*" http://github.com/list
get "refused | *not an address*" https://github.com@stranger.test/list
n=$((n+1)); build/fetch-test get "$WEB" tls/roots.pem $R/list 5000 1 20000 | grep -q "^not safe" || { bad=1; echo "NOT OK: our own authority is accepted with the real list"; }
n=$((n+1)); build/fetch-test get 9 "$T/roots" $R/list 5000 1 20000 | grep -q "^no network" || { bad=1; echo "NOT OK: nobody there"; }
# All that is told about whoever asks.
n=$((n+1)); [ "$(build/fetch-test get "$WEB" "$T/roots" $R/asked 5000 1 20000 | cut -d'|' -f3 | cut -d' ' -f2)" = "$(printf 'GET /asked HTTP/1.1\r\nHost: raw.githubusercontent.com\r\nUser-Agent: Chancla\r\nAccept: */*\r\nConnection: close\r\n\r\n' | wc -c | tr -d ' ')" ] || { bad=1; echo "NOT OK: it says more than it should"; }

give() { n=$((n+1)); said=$(build/fetch-test give "$1" "$2" 2>&1) || true; case $said in $3) ;; *) bad=1; echo "NOT OK: give: $said" ;; esac; }
python3 -I -c 'import sys; open(sys.argv[1],"wb").write(b"\x7fELF"+bytes(3000000)); open(sys.argv[2],"wb").write(b"\x7fELFSPEAKS"+bytes(3000)); open(sys.argv[3],"wb").write(b"nothing")' "$T/a" "$T/b" "$T/c"
give "$LOADER" "$T/a" "good | it took the file |*"; sleep 1; cmp -s "$T/a" "$T/given" || { bad=1; echo "NOT OK: the loader got something else"; }
give "$LOADER" "$T/b" "good | it took the file and says: hello |*"
give "$LOADER" "$T/c" "not started | it says: *nknown payload format |*"
give 9 "$T/a" "no loader | *"
[ $bad = 0 ] || exit 1
echo "updating: all $n good"
