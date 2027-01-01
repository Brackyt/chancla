#!/bin/sh
# Builds Chancla.elf, Chancla-leave.elf that takes it out again, Chancla-dump.elf and Chancla-log.elf for tools/receive.py, and
# Chancla-hidden-test.elf that acts as if the game hid its code, and Chancla-update-test.elf that has a newer build in itself and
# takes that for a release, into out/. Sends nothing anywhere.
set -eu
cd "$(dirname "$0")"
LLVM=${LLVM:-$(brew --prefix llvm@18)/bin}
export LLVM_CONFIG="$LLVM/llvm-config" PS5_PAYLOAD_SDK="${PS5_PAYLOAD_SDK:-$PWD/sdk}"
rm -rf build/gen build/guest build/host; mkdir -p build/gen build/guest build/host build/tls out
python3 tools/facts.py facts build/gen
python3 tools/tables.py data build/gen/tables.h
python3 tools/words.py build/gen/words.h

# All of these in parallel, and stop when one fails.
jobs=
go() { "$@" & jobs="$jobs $!"; }
finish() { for j in $jobs; do wait "$j" || exit 1; done; jobs=; }

# The part for the game: no library, no thread variables, small stack frames, nothing that runs before it is called.
GAME="--target=x86_64-unknown-none-elf -std=c++20 -O2 -ffreestanding -nostdinc++ -fno-builtin -fno-math-errno -fno-exceptions -fno-rtti -fno-threadsafe-statics
  -fno-stack-protector -fno-jump-tables -fvisibility=hidden -fPIE -Wall -Wextra -Werror -Wglobal-constructors -Wframe-larger-than=1500
  -Ibuild/gen -Ishared -Iguest/core -Iguest/ui -Iguest/play"
for f in guest/*/*.cpp; do go "$LLVM/clang++" $GAME -c "$f" -o "build/guest/$(basename "$f" .cpp).o"; done
go "$LLVM/clang" --target=x86_64-unknown-none-elf -c guest/core/entry.S -o build/guest/entry.o
finish
"$LLVM/ld.lld" -pie --no-dynamic-linker -z text -z norelro -e 0 --no-undefined --orphan-handling=error -T guest/core/guest.ld -o build/guest.elf build/guest/*.o
python3 tools/pack.py build/guest.elf build/guest.bin
if [ "${1:-}" = guest ]; then exit 0; fi

CXX="$PS5_PAYLOAD_SDK/bin/prospero-clang++"
HOST="-std=c++20 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -Ibuild/gen -Ishared -Ihost -ffile-prefix-map=$PWD/="
[ -d tls ] || { echo "first: sh get-tls.sh"; exit 1; }
TLS="-Ihost -Itls/include -Itls/library -DMBEDTLS_CONFIG_FILE=\"tls_config.h\""
for f in image inspect pages session update sha256 manager copies names place ps5 leave main dumper dump log; do go "$CXX" $HOST -c "host/$f.cpp" -o "build/host/$f.o"; done
for f in fetch online; do go "$CXX" $HOST $TLS -c "host/$f.cpp" -o "build/host/$f.o"; done
# The two of the test of an update. Their names stand between the newest release and the next one.
for v in 1:10 2:11; do for f in session update main; do go "$CXX" $HOST "-DCHANCLA_BUILD=\"1.2.0 test ${v#*:}\"" -c "host/$f.cpp" -o "build/host/$f-${v%:*}.o"; done; done
go "$CXX" $HOST $TLS -DCHANCLA_PRETENDED -c host/online.cpp -o build/host/online-pretended.o
# Somebody else's code, and it only changes with get-tls.sh or its settings.
if [ ! -f build/tls/all.a ] || [ host/tls_config.h -nt build/tls/all.a ] || [ tls/roots.pem -nt build/tls/all.a ]; then
  rm -f build/tls/*
  for f in tls/library/*.c; do go "$PS5_PAYLOAD_SDK/bin/prospero-clang" -O2 $TLS -ffile-prefix-map="$PWD/=" -c "$f" -o "build/tls/$(basename "$f" .c).o"; done
  finish
  "$LLVM/llvm-ar" rcs build/tls/all.a build/tls/*.o
fi
# Acts as if the code was hidden, to try that way on a copy that shows it.
go "$CXX" $HOST -DCHANCLA_ACT_HIDDEN -c host/ps5.cpp -o build/host/ps5-hidden.o
go "$PS5_PAYLOAD_SDK/bin/prospero-clang" "-DCHANCLA_GUEST=\"build/guest.bin\"" -c host/guest.S -o build/host/guest.o
go "$PS5_PAYLOAD_SDK/bin/prospero-clang" "-DCHANCLA_ROOTS=\"tls/roots.pem\"" -c host/roots.S -o build/host/roots.o
finish
cd build/host
BOTH="ps5.o image.o inspect.o pages.o sha256.o" MENU="guest.o fetch.o manager.o copies.o names.o place.o roots.o ../tls/all.a"
link() { out=$1; shift; go "$CXX" -Wl,--strip-debug -o "../../out/$out.elf" "$@"; }
link Chancla main.o $MENU online.o $BOTH session.o update.o
link Chancla-hidden-test main.o $MENU online.o ps5-hidden.o image.o inspect.o pages.o sha256.o session.o update.o
link newer main-2.o $MENU online.o $BOTH session-2.o update-2.o
link Chancla-dump dump.o dumper.o $BOTH session.o update.o
link Chancla-log log.o $BOTH session.o update.o
link Chancla-leave leave.o $BOTH session.o update.o
finish
mv ../../out/newer.elf newer.elf
printf '{"payloads":[{"id":"chancla","version":"1.2.0 test 11","url":"https://github.com/Brackyt/chancla/releases/download/none/Chancla.elf","checksum":"%s"}]}' "$(shasum -a 256 newer.elf | cut -d' ' -f1)" > newer.json
go "$PS5_PAYLOAD_SDK/bin/prospero-clang" -c ../../sim/net/pretended.S -o pretended.o
finish
link Chancla-update-test main-1.o pretended.o $MENU online-pretended.o $BOTH session-1.o update-1.o
finish
cd ../../out && shasum -a 256 ./*.elf | tee SHA256SUMS
