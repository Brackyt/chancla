#!/bin/sh
# Our code for the game, built for this computer with the compiler's checks for every access of memory, put into the
# pretended game by the real loader. test.sh does the same with the very bytes that go to the console, which needs Rosetta.
set -eu
cd "$(dirname "$0")"
mkdir -p build/gen build/native build/pictures
[ "${SKIP_BUILD:-}" ] || sh build.sh guest
set -- "${1:-}" $(python3 -c "import struct;h=struct.unpack('<9I',open('build/guest.bin','rb').read(36));print(h[3],h[4])")
FLAGS="-DCHANCLA_SIZE=$2 -DCHANCLA_AT=$3 -DCHANCLA_AT_TEXT=\"$3\" -std=c++20 -O1 -g -DSIM_NATIVE -fbracket-depth=600 -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=vptr,function -Wall -Wextra -Wno-cast-function-type-mismatch -Wno-unused-parameter -Ibuild/gen -Ishared"
jobs=
rm -f build/native/*.o
for f in guest/*/*.cpp sim/*.cpp host/image.cpp host/inspect.cpp host/pages.cpp host/session.cpp host/update.cpp host/sha256.cpp host/dumper.cpp; do
  o="build/native/$(echo "$f" | tr '/' '_' | sed 's/cpp$/o/')"
  case $f in guest/*) OURS="-Iguest/core -Iguest/ui -Iguest/play" ;; *) OURS="-Ihost -Isim" ;; esac
  c++ $FLAGS $OURS -c "$f" -o "$o" & jobs="$jobs $!"
done
for j in $jobs; do wait "$j" || exit 1; done
c++ -fsanitize=address,undefined -dynamiclib -o build/native/guest.dylib build/native/guest_*.o build/native/sim_native_guest.o
c++ -fsanitize=address,undefined -o build/sim-native build/native/sim_tests.o build/native/sim_world.o build/native/sim_rooms.o build/native/host_*.o
c++ -fsanitize=address,undefined -o build/fake-console build/native/sim_fake_console.o build/native/sim_world.o build/native/sim_rooms.o build/native/host_*.o
if [ "${1:-}" = build ]; then exit 0; fi
# Each test in a process of its own with a log of its own, a few at once. Give a number to run only every third one: 0, 1, 2. SKIP_BUILD=1 takes what is there.
rm -rf build/logs; mkdir -p build/logs
export ASAN_OPTIONS=symbolize=0
build/sim-native list | awk -v p="${1:-}" 'p == "" || NR % 3 == p' > build/logs/list
<build/logs/list tr '\n' '\0' | xargs -0 -n 1 -P 7 sh -c 'perl -e "alarm 50; exec @ARGV" build/sim-native build/guest.bin "$0" > "build/logs/$0.log" 2>&1 || true'
failed=0
while read -r t; do
  grep -q "^ok    $t\$" "build/logs/$t.log" || { failed=1; echo "NOT OK: $t"; grep -vE '^ok|^=*$' "build/logs/$t.log" | head -12 | cut -c1-200; }
done < build/logs/list
[ $failed = 0 ] || exit 1
echo "all $(wc -l < build/logs/list | tr -d ' ') passed, $(awk '/ checks, /{n+=$1} END{print n}' build/logs/*.log) checks"
