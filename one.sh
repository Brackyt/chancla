#!/bin/sh
# One native test, stopped after $2 seconds.
cd "$(dirname "$0")"
perl -e 'alarm shift; exec @ARGV' "${2:-25}" build/sim-native build/guest.bin "$1" > "build/one-$$.log" 2>&1; e=$?
grep -vE "^    #[0-9]+ .*(libdyld|libsystem|<null>)" "build/one-$$.log" | head -${3:-30} | cut -c1-230; echo "end $e: $1"; rm -f "build/one-$$.log"
