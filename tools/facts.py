#!/usr/bin/env python3
"""facts/*.txt -> facts.h (names, for both sides), fact_tables.h (numbers, for the loader), fact_signs.h (for the tests)."""
import sys
from pathlib import Path

KINDS = {"call": 2, "slot": 2, "import": 2, "routine": 1, "datum": 1, "native": 2, "number": 1}


def camel(name):
    return "".join(part.capitalize() for part in name.split("_"))


def read(path):
    out = {"rows": {}}
    for number, line in enumerate(path.read_text().splitlines(), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        where = f"{path.name}:{number}"
        if words[0] in ("version", "image", "code", "room", "tried"):
            out[words[0]] = words[1]
        elif words[0] == "titles":
            out["titles"] = words[1:]
        elif words[0] in KINDS:
            kind, name, need, *numbers = words
            sign = numbers.pop() if kind == "native" else ""
            if need not in ("core", "option"):
                sys.exit(f"{where}: core or option, not {need}")
            if numbers == ["-"] and need == "option":
                numbers = ["0", "0"]  # known to be unknown: the option is greyed out
            elif numbers == ["-"]:
                sys.exit(f"{where}: {name} is needed by the engine itself, so it cannot be unknown")
            elif len(numbers) != KINDS[kind]:
                sys.exit(f"{where}: {name} needs {KINDS[kind]} number(s)")
            if name in out["rows"]:
                sys.exit(f"{where}: {name} is there twice")
            out["rows"][name] = (kind, need, int(numbers[0], 0), int(numbers[1], 0) if len(numbers) > 1 else 0, sign)
        else:
            sys.exit(f"{where}: what is {words[0]}?")
    if out.get("version") != path.stem or not {"titles", "image", "code", "room"} <= set(out) or out.get("tried") not in ("yes", "no"):
        sys.exit(f"{path.name}: needs version (as the file name), titles, image, code, room, and tried as yes or no")
    return out


def main(folder, target):
    versions = [read(p) for p in sorted(Path(folder).glob("*.txt"), reverse=True)]  # the newest first
    names = list(versions[0]["rows"])
    for v in versions:
        if list(v["rows"]) != names:
            sys.exit(f"{v['version']}: not the same names in the same order as {versions[0]['version']}")
    target = Path(target)
    target.mkdir(parents=True, exist_ok=True)
    head = "// Made by tools/facts.py. Do not edit.\n#pragma once\n#include <stdint.h>\n"
    (target / "facts.h").write_text(
        head + "namespace chancla {\nenum class Fact : uint32_t {\n" + "".join(f"    {camel(n)},\n" for n in names)
        + f"}};\ninline constexpr uint32_t factCount = {len(names)};\n}}\n")
    body = head + '#include "version.h"\nnamespace chancla {\ninline constexpr const char* factNames[] = {\n'
    body += "".join(f'    "{n}",\n' for n in names) + "};\ninline constexpr Version versions[] = {\n"
    for v in versions:
        body += f'    {{"{v["version"]}", {{' + ", ".join(f'"{t}"' for t in v["titles"]) + f'}}, {v["image"]}, {v["code"]}, {v["room"]}, {"true" if v["tried"] == "yes" else "false"}, {{\n'
        for name in names:
            kind, need, address, extra, _ = v["rows"][name]
            body += f"        {{Kind::{kind.capitalize()}, {'true' if need == 'core' else 'false'}, {address:#x}, {extra:#x}ull}}, // {name}\n"
        body += "    }},\n"
    (target / "fact_tables.h").write_text(body + "};\n}\n")
    signs = ",".join(f'"{versions[0]["rows"][n][4]}"' for n in names)
    (target / "fact_signs.h").write_text(head + f"namespace chancla {{\ninline constexpr const char* factSigns[] = {{{signs}}};\n}}\n")


main(*sys.argv[1:3])
