#!/bin/sh
# Builds chancla.elf, chancla-leave.elf that takes it out again, chancla-dump.elf and chancla-log.elf for tools/receive.py, and
# chancla-hidden-test.elf that acts as if the game hid its code, into out/. Sends nothing anywhere.
set -eu
cd "$(dirname "$0")"
LLVM=${LLVM:-$(brew --prefix llvm@18)/bin}
export LLVM_CONFIG="$LLVM/llvm-config" PS5_PAYLOAD_SDK="${PS5_PAYLOAD_SDK:-$PWD/sdk}"
rm -rf build/gen build/guest build/host; mkdir -p build/gen build/guest build/host out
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
for f in image inspect pages session ps5 leave main dumper dump log; do go "$CXX" $HOST -c "host/$f.cpp" -o "build/host/$f.o"; done
# Acts as if the code was hidden, to try that way on a copy that shows it.
go "$CXX" $HOST -DCHANCLA_ACT_HIDDEN -c host/ps5.cpp -o build/host/ps5-hidden.o
go "$PS5_PAYLOAD_SDK/bin/prospero-clang" "-DCHANCLA_GUEST=\"build/guest.bin\"" -c host/guest.S -o build/host/guest.o
finish
cd build/host
go "$CXX" -Wl,--strip-debug -o ../../out/chancla.elf main.o guest.o image.o inspect.o pages.o session.o ps5.o
go "$CXX" -Wl,--strip-debug -o ../../out/chancla-hidden-test.elf main.o guest.o image.o inspect.o pages.o session.o ps5-hidden.o
go "$CXX" -Wl,--strip-debug -o ../../out/chancla-dump.elf dump.o dumper.o ps5.o session.o image.o inspect.o pages.o
go "$CXX" -Wl,--strip-debug -o ../../out/chancla-log.elf log.o ps5.o session.o image.o inspect.o pages.o
go "$CXX" -Wl,--strip-debug -o ../../out/chancla-leave.elf leave.o ps5.o session.o image.o inspect.o pages.o
finish
cd ../../out && shasum -a 256 ./*.elf | tee SHA256SUMS
