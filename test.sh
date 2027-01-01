#!/bin/sh
# Builds the part for the game exactly as for the console, and runs it with the loader's logic in our own pretended game.
# With a name, only that test.
set -eu
cd "$(dirname "$0")"
sh build.sh guest
mkdir -p build/pictures build/sim.o
jobs=
for f in sim/world.cpp sim/tests.cpp host/image.cpp host/inspect.cpp host/pages.cpp host/session.cpp host/update.cpp host/sha256.cpp; do
  c++ -arch x86_64 -std=c++20 -O1 -g -Wall -Wextra -Wno-cast-function-type-mismatch -Ibuild/gen -Ishared -Ihost -Isim -c "$f" -o "build/sim.o/$(basename "$f" .cpp).o" & jobs="$jobs $!"
done
for j in $jobs; do wait "$j" || exit 1; done
c++ -arch x86_64 -Wl,-pagezero_size,0x10000 -o build/sim build/sim.o/*.o
if [ "${1:-}" = build ]; then exit 0; fi
if [ -n "${1:-}" ]; then exec build/sim build/guest.bin "$1"; fi
# Each test in a process of its own, a few at once, and none may take longer than this many seconds.
PART=${PART:-}
build/sim list | awk -v p="$PART" 'p == "" || NR % 3 == p' > build/list
<build/list tr '\n' '\0' | xargs -0 -n 1 -P 8 perl -e 'alarm 100; exec "build/sim", "build/guest.bin", $ARGV[0]' > build/tests.log 2>&1 || true
grep -v ' checks, ' build/tests.log
[ "$(grep -c '^ok ' build/tests.log)" = "$(cat build/list | wc -l | tr -d ' ')" ] || { echo "NOT ALL PASSED"; exit 1; }
awk '/ checks, /{n+=$1} END{print "all passed, " n " checks"}' build/tests.log
