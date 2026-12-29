#!/usr/bin/env python3
"""Compares every native in facts/ with a table made by somebody else (id -> address), given as a text file."""
import re
import sys
from pathlib import Path

facts, table = Path(sys.argv[1]).read_text(), Path(sys.argv[2]).read_text(errors="replace")
known = {}
for line in table.splitlines():
    numbers = [int(n, 0) for n in re.findall(r"0x[0-9a-fA-F]+|\b[1-9][0-9]+", line)]
    ids = [n for n in numbers if n >> 48]
    places = [n for n in numbers if 0x1000 < n < 0x9300000]
    if len(ids) == 1 and places:
        known.setdefault(ids[0], set()).update(places)
good, bad = 0, []
for line in facts.splitlines():
    if line.startswith("native "):
        _, name, _, address, uid, *_ = line.split()
        places = known.get(int(uid, 16), set())
        if places & {int(address, 16), int(address, 16) - 0x400000}: good += 1
        else: bad.append((name, address, uid, [hex(p) for p in places]))
print(f"{good} natives agree with {len(known)} known ones")
for b in bad[:20]: print("  differs:", *b)
sys.exit(bool(bad))
