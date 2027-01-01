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
c++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -Werror $TLS -Ibuild/gen -Ishared sim/net/fetch_test.cpp host/fetch.cpp host/manager.cpp host/copies.cpp host/names.cpp host/place.cpp host/sha256.cpp build/tls-native/*.o -o build/fetch-test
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
read -r WEB LOADER MANAGER NAMES < "$T/ports"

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

# The file that was started, in Payload Manager: $1 how that behaves, $2 its path for the file, $3 what has to come out.
store() { n=$((n+1)); printf %s "$1" > "$T/how"; rm -f "$T/stored"; said=$(build/fetch-test store "$MANAGER" "$2" 1.3.0 "$T/a" 2>&1) || true; case $said in $3) ;; *) bad=1; echo "NOT OK: store, $1: $said" ;; esac; }
L=/data/pldmgr/payloads/local I=/data/pldmgr/payloads/repo/chancla@1a2b3c4d/Chancla_v1.1.0.elf
kept() { n=$((n+1)); [ "$(head -1 "$T/stored" | tr -d '\n')" = "/manage:upload?filename=$1&mode=replace" ] && tail -n +2 "$T/stored" | cmp -s - "$T/a" || { bad=1; echo "NOT OK: kept as $(head -1 "$T/stored")"; }; }
store good $L/chancla/Chancla.elf "good | local/chancla is Chancla.elf now *"; kept Chancla.elf
store good $L/chancla/Chancla_v1.1.0.elf "good | *"; kept Chancla_v1.3.0.elf
store good $L/chancla-update-test/Chancla-update-test.elf "good | *"; kept Chancla-update-test.elf
store good "$L/my-chancla/my chancla-ps5.elf" "good | *"; kept my%20chancla-ps5.elf
store good "$L/chancla/Chancla-1.1.0-ps5.elf" "good | *"; kept Chancla-1.3.0-ps5.elf
store good $I "good | repo/chancla@1a2b3c4d is v1.3.0 now *"
store behind $I "not stored | it has v1.1.0 *"
store busy $I "not stored | answer 409 busy *"
store full $L/chancla/Chancla.elf "not stored | *"
store off $L/chancla/Chancla.elf "not stored | its Payload API is switched off *"
store old $L/chancla/Chancla.elf "not stored | it is too old *"
for p in $L/chancla-2/Chancla.elf $L/chancla-leave/Chancla-leave.elf $L/ftpsrv/ftpsrv.elf /data/other/Chancla.elf $L/../../x/Chancla.elf $L/chancla/Chancla /data/pldmgr/payloads/repo/other@1/Chancla.elf; do store good "$p" "not stored | not a file that can be replaced *"; done
MANAGER=9; store good $L/chancla/Chancla.elf "not stored | it does not answer*"; MANAGER=$(cut -d' ' -f3 "$T/ports")

# Where it came from: who sent it is at the other end of its output, and has hung up already.
n=$((n+1)); python3 -I - build/fetch-test "$MANAGER" "$T/how" <<'END' || bad=1
import socket, subprocess, sys
tool, manager, how = sys.argv[1:]
def ask(line, newest, port=manager):
    open(how, "w").write(newest)
    return subprocess.run([tool, "from", port], stdout=line, stderr=subprocess.PIPE, text=True).stderr.strip()
def sent_here():
    door = socket.create_server(("127.0.0.1", 0))
    sender = socket.create_connection(door.getsockname())
    line = door.accept()[0]
    sender.sendall(b"file"), sender.close(), line.recv(10)
    return line
away = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)  # with this kind nothing is sent, and the other end is known all the same
away.connect(("192.0.2.7", 9))
ours, other = "/data/pldmgr/payloads/local/chancla/Chancla.elf", "/data/pldmgr/payloads/local/ftpsrv/ftpsrv.elf"
drive = "/mnt/usb0/Chancla.elf"
wanted = [(ask(sent_here(), ours), "here " + ours), (ask(sent_here(), other), "here"), (ask(sent_here(), drive), "here " + drive), (ask(sent_here(), "/mnt/usb0/ps5_autoloader/Chancla.elf"), "here"), (ask(sent_here(), ours, "9"), "here"), (ask(away, other), "device"), (ask(subprocess.DEVNULL, other), "here"), (ask(subprocess.DEVNULL, ours), "here " + ours)]
for got, right in wanted:
    if got != right: print("NOT OK: from:", got, "and not", right)
sys.exit(any(g != r for g, r in wanted))
END

# A pretended console with the folders that HENs and launchers use. Only files with our mark count, whatever they are called.
M="CHANCLA-MENU-FILE:1.1.0;" D="$T/console"; mkdir -p "$D/data" "$D/mnt"
file() { mkdir -p "$D/$(dirname "$1")"; python3 -I -c 'import sys; open(sys.argv[1],"wb").write(b"\x7fELF"+bytes(int(sys.argv[3])-4)+sys.argv[2].encode()+bytes(1000000))' "$D/$1" "$2" "${3:-700000}"; }
search() { n=$((n+1)); said=$(build/fetch-test search "$MANAGER" "$D" 1.1.0 "${2:-0}" 2>&1) || true; [ "$said" = "$1" ] || { bad=1; echo "NOT OK: search: $said"; echo "   wanted: $1"; }; }
search unknown
file data/nexHEN/payloads/other.elf "CHANCLA-MENU-FILE:1.0.0;"; file data/nexHEN/payloads/test.elf "CHANCLA-MENU-FILE:1.1.0 test 2;"; file data/chancla/Chancla.elf "$M"; file data/ps5_autoloader/Chancla.elf "$M"; file data/pldmgr/payloads/local/chancla/Chancla.elf "$M"; file data/nexHEN/payloads/.hidden.elf "$M"; file data/nexHEN/payloads/a/b/c/deep.elf "$M"; file data/nexHEN/payloads/Chancla.txt "$M"
ln -s "$D/data/chancla/Chancla.elf" "$D/data/nexHEN/payloads/link.elf"
search unknown
P=/data/pldmgr/payloads/local
printf '{"items":[{"slot":"local/ftpsrv","path":"%s/ftpsrv/ftpsrv.elf"},{"path": "%s/chancla/Chancla.elf"},{"path": "%s/chancla-leave/Chancla-leave.elf"}],"usb":["/mnt/usb0/Chancla.elf"]}' $P $P $P > "$T/has"
search "manager $P/chancla/Chancla.elf"; search unknown 2
printf '{"items":[{"path":"%s/chancla/Chancla.elf"},{"path":"%s/chancla-old/chancla-old.elf"}]}' $P $P > "$T/has"; search unknown; rm "$T/has"
file mnt/usb0/Chancla.elf "$M"; file mnt/usb1/pldmgr/x.elf "$M"; search "folder /mnt/usb0/Chancla.elf /mnt/usb1/pldmgr/x.elf"
file data/homebrew/Chancla/eboot.elf "$M"; search "folder /data/homebrew/Chancla/eboot.elf"
file "data/nexHEN/payloads/gta/my menu.elf" "$M" 262130; file data/payloads/one.BIN "$M" 262144; file data/etaHEN/payloads/Chancla.elf "$M"; file mnt/ext3/payloads/c.elf "$M" 5000000
search "folder /data/payloads/one.BIN /data/etaHEN/payloads/Chancla.elf /data/nexHEN/payloads/gta/my menu.elf /data/homebrew/Chancla/eboot.elf /mnt/ext3/payloads/c.elf"

# In their place: the same name, the same rights, nothing else in the folder. Or the old one stays as it was.
n=$((n+1)); E="$D/data/etaHEN/payloads"; chmod 751 "$E/Chancla.elf"; build/fetch-test replace 1.3.0 "$T/a" "$E/Chancla.elf" "$D/data/payloads/one.BIN" | grep -q "^good" && cmp -s "$T/a" "$E/Chancla.elf" && cmp -s "$T/a" "$D/data/payloads/one.BIN" && [ "$(ls -A "$E")" = Chancla.elf ] && [ "$(stat -f %Lp "$E/Chancla.elf")" = 751 ] || { bad=1; echo "NOT OK: replaced"; }
n=$((n+1)); H="$D/data/homebrew/Chancla"; cp "$H/eboot.elf" "$T/was"; chmod 555 "$H"; build/fetch-test replace 1.3.0 "$T/a" "$H/eboot.elf" | grep -q "^not stored | .*eboot.elf: its folder cannot be written to" && cmp -s "$T/was" "$H/eboot.elf" || { bad=1; echo "NOT OK: a folder that is closed"; }; chmod 755 "$H"
n=$((n+1)); build/fetch-test replace 1.3.0 "$T/a" "$D/data/nexHEN/payloads/link.elf" "$D/nothing.elf" | grep -q "^not stored | .*it is gone.*it is gone" && [ -L "$D/data/nexHEN/payloads/link.elf" ] && [ ! -e "$D/nothing.elf" ] || { bad=1; echo "NOT OK: a link, or nothing"; }
n=$((n+1)); ( ulimit -f 2000; trap '' XFSZ; build/fetch-test replace 1.3.0 "$T/a" "$H/eboot.elf" ) | grep -q "^not stored | .*not enough room" && cmp -s "$T/was" "$H/eboot.elf" && [ "$(ls -A "$H")" = eboot.elf ] || { bad=1; echo "NOT OK: no room"; }

# Names. Those that wait for an answer do so at the same time.
i=0; while read -r what right servers; do i=$((i+1)); (build/fetch-test name "$what" "$NAMES" $servers > "$T/name$i" 2>&1; echo "$what $right" > "$T/right$i") & done <<END
github.com 140.82.121.4 127.0.0.1
cut.test nothing 127.0.0.1
loop.test nothing 127.0.0.1
silent.test nothing 127.0.0.1
none.test nothing 127.0.0.1
github.com 140.82.121.4 127.0.0.2 127.0.0.1
a..b nothing 127.0.0.1
END
for j in $(seq $i); do for k in $(seq 100); do [ -f "$T/right$j" ] && break; sleep 0.1; done; n=$((n+1)); [ "$(cut -d' ' -f2 "$T/right$j")" = "$(cat "$T/name$j")" ] || { bad=1; echo "NOT OK: name $(cat "$T/right$j"): $(cat "$T/name$j")"; }; done
[ $bad = 0 ] || exit 1
echo "updating: all $n good"
