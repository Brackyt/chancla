#!/bin/sh
# chancla-dump.elf and tools/receive.py against a console that is only pretended. Needs build.sh and test-native.sh build before.
set -eu
cd "$(dirname "$0")"
export ASAN_OPTIONS=symbolize=0
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
run() { # what the pretended console does, its port, what has to be said, how many files there are after it
  build/fake-console "$2" $1 > "$T/console" 2>&1 & C=$!
  while ! grep -q ready "$T/console"; do sleep 0.05; done
  python3 -I tools/receive.py 127.0.0.1 --port "$2" --to "$T/dumps" > "$T/said" 2>&1 || true
  wait $C || true
  grep -q "$3" "$T/said" && [ "$(find "$T/dumps" -type f | wc -l | tr -d ' ')" = "$4" ] || { echo "NOT OK: $1"; tail -3 "$T/said" "$T/console"; exit 1; }
}
run hidden 19021 "ended too early" 0
run breaks 19022 "ended too early" 0
run wrong 19023 "checksum is wrong" 0
run "" 19024 "checksum good" 1
tail -3 "$T/said"
mkdir "$T/there"; printf 'one\ntwo\n' > "$T/there/chancla.log"
build/fake-console 19025 log "$T/there/" > "$T/console" 2>&1 & C=$!
while ! grep -q ready "$T/console"; do sleep 0.05; done
python3 -I tools/receive.py 127.0.0.1 --port 19025 --log --to "$T/logs" > "$T/said" 2>&1 || true
wait $C || true
cmp -s "$T/there/chancla.log" "$T/logs/chancla.log" && [ "$(ls "$T/logs")" = chancla.log ] || { echo "NOT OK: the log"; cat "$T/said" "$T/console"; exit 1; }
echo "receiving: all good"
