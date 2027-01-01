#!/bin/sh
# Fetches the PS5 payload SDK at the exact commit that Chancla is built with, and builds it into sdk/. Takes a few minutes.
# The released SDK v0.50 is too old: it does not know the newest firmwares, and what it builds would not start there.
set -eu
cd "$(dirname "$0")"
COMMIT=ca939c8d983adfce23df9d58d803695452424e3b
export LLVM_CONFIG=${LLVM_CONFIG:-$(brew --prefix llvm@18)/bin/llvm-config}
[ -d sdk-source ] || git clone -q https://github.com/ps5-payload-dev/sdk.git sdk-source
git -C sdk-source checkout -q $COMMIT
make -C sdk-source DESTDIR="$PWD/sdk" install
# The SDK's script for the C++ library asks for wget. curl does the same and is on every Mac.
if ! command -v wget >/dev/null; then
  mkdir -p sdk-source/.tools
  printf '#!/bin/sh\n[ "$1" = -O ] || exit 1\nexec curl -fsSL --retry 3 -o "$2" "$3"\n' > sdk-source/.tools/wget
  chmod +x sdk-source/.tools/wget
  PATH="$PWD/sdk-source/.tools:$PATH"
fi
(cd sdk-source && PS5_PAYLOAD_SDK="$OLDPWD/sdk" ./libcxx.sh)
echo "the SDK is in sdk/"
sh get-tls.sh
