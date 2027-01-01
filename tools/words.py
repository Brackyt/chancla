#!/usr/bin/env python3
"""lang/*.tsv (English, tab, translation) -> words.h. A run of digits is written as #, and stands in both columns.
Without a target it lists the texts of the menu that a language does not have yet."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
MOST = 94  # bytes that a row's hint can hold


def joaat(b):
    h = 0
    for c in b:
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def used():
    """Every text of ours that can be on the screen."""
    texts = {}
    files = sorted(root.glob("guest/play/*.cpp")) + [root / "guest/ui" / n for n in ("menu.cpp", "problems.cpp", "keyboard.cpp", "updates.cpp")] + sorted(root.glob("guest/look/*.cpp")) + [root / "guest/ui/look.h"]
    for path in files:
        for line in path.read_text().splitlines():
            line = re.sub(r'(?<!:)//.*', "", line)
            if "#include" in line or "static_assert" in line:
                continue
            line = re.sub(r'(report|joaat)\((?:[^()"]|"(?:[^"\\]|\\.)*")*\)', "", line)
            for t in re.findall(r'"((?:[^"\\]|\\.)*)"', line):
                if re.search(r"[A-Za-z]{2}", t) and not re.search(r"[@_\\]|^[a-z]+[A-Z]|^[A-Z]\d$", t):
                    texts.setdefault(re.sub(r"\d+", "#", t), path.name)
    source = (root / "tools/tables.py").read_text()
    for name in ("VEHICLES", "ORDER", "PEOPLE", "OBJECTS", "PLACES", "MOVES", "KINDS"):
        for t in re.findall(r'"([^"]+)"', re.search(name + r" = \[(.*?)\]", source, re.S)[1]):
            texts.setdefault(t, "groups")
    return texts


def read(path):
    out = {}
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("// "):
            continue
        parts = line.split("\t")
        if len(parts) != 2 or not parts[1]:
            sys.exit(f"{path.name}:{n}: two columns are needed")
        if parts[0] in out:
            sys.exit(f"{path.name}:{n}: there twice: {parts[0]}")
        if parts[0].count("#") != parts[1].count("#"):
            sys.exit(f"{path.name}:{n}: another number of #: {parts[0]}")
        if len(parts[1].encode()) > MOST:
            sys.exit(f"{path.name}:{n}: {len(parts[1].encode())} bytes, {MOST} is the most: {parts[1]}")
        out[parts[0]] = parts[1]
    return out


languages = sorted((root / "lang").glob("*.tsv"))
if len(sys.argv) == 1:
    texts = used()
    for path in languages:
        known = read(path)
        for t in (t for t in texts if t not in known):
            print(f"{path.stem}\t{texts[t]}\t{t}")
        for t in (t for t in known if t not in texts):
            print(f"{path.stem}\tnot used any more\t{t}")
    sys.exit()

pool, body = bytearray(b"\0"), []
for path in languages:
    rows = []
    for english, there in read(path).items():
        rows.append((joaat(english.encode()), len(pool)))
        pool += there.encode() + b"\0"
    rows.sort()
    if len({r[0] for r in rows}) != len(rows):
        sys.exit("words: two texts have the same number")
    body.append(f"inline constexpr Word {path.stem}[] = {{" + ",".join(f"{{{k:#x},{p}}}" for k, p in rows) + "};")
    print(f"words: {path.stem}, {len(rows)} texts")
Path(sys.argv[1]).write_text("// Made by tools/words.py. Do not edit.\n#pragma once\n#include <stdint.h>\nnamespace chancla::words {\nstruct Word { uint32_t key, place; };\n"
                             + "\n".join(body) + "\ninline constexpr unsigned char pool[] = {" + ",".join(map(str, pool)) + "};\n}\n")
