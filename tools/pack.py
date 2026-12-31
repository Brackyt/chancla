#!/usr/bin/env python3
"""guest.elf -> guest.bin, in the form that host/image.cpp reads. Refuses anything the loader could not place."""
import struct
import sys
from pathlib import Path

PAGE = 0x4000
WANTED = ["chancla_link", "chancla_enter_frame", "chancla_enter_render", "chancla_enter_pad", "chancla_enter_script", "chancla_enter_law"]


def main(source, target):
    elf = Path(source).read_bytes()
    at, = struct.unpack_from("<Q", elf, 0x28)
    size, count, names = struct.unpack_from("<HHH", elf, 0x3A)
    keys = ("name", "type", "flags", "address", "offset", "size", "link", "info", "align", "each")
    parts = [dict(zip(keys, struct.unpack_from("<IIQQQQIIQQ", elf, at + i * size))) for i in range(count)]

    def text(base, offset):
        start = base + offset
        return elf[start:elf.index(b"\0", start)].decode()

    for p in parts:
        p["name"] = text(parts[names]["offset"], p["name"])
    loaded = [p for p in parts if p["flags"] & 2 and p["size"]]
    code = next(p for p in loaded if p["name"] == ".code")
    work = next(p for p in loaded if p["name"] == ".work")
    if code["address"] != 0 or work["address"] % PAGE or work["address"] < code["size"]:
        sys.exit("pack: code and data share a page")
    total = max(p["address"] + p["size"] for p in loaded)
    body = bytearray(work["address"] + work["size"])
    for p in (code, work):
        body[p["address"]:p["address"] + p["size"]] = elf[p["offset"]:p["offset"] + p["size"]]

    moves = []
    for p in loaded:
        if p["type"] != 4:
            continue
        for o in range(p["offset"], p["offset"] + p["size"], 24):
            place, info, to = struct.unpack_from("<QQq", elf, o)
            if info != 8:
                sys.exit(f"pack: relocation {info:#x} at {place:#x}")
            if not work["address"] <= place <= len(body) - 8:
                sys.exit(f"pack: an address to fill in at {place:#x}, outside the data")
            moves.append((place, to))

    table = next(p for p in parts if p["type"] == 2)
    strings = parts[table["link"]]["offset"]
    symbols = {}
    for o in range(table["offset"], table["offset"] + table["size"], 24):
        name, _, _, section, value, _ = struct.unpack_from("<IBBHQQ", elf, o)
        if section:
            symbols[text(strings, name)] = value
    places = [symbols[name] for name in WANTED]
    if places[0] < work["address"] or any(p >= code["size"] for p in places[1:]):
        sys.exit("pack: a symbol is in the wrong part")
    whole = (total + PAGE - 1) // PAGE * PAGE
    head = struct.pack("<10I", 0x31474956, work["address"], len(body), whole, *places) + struct.pack("<I", len(moves))
    Path(target).write_bytes(head + b"".join(struct.pack("<II", *m) for m in moves) + body)
    print(f"guest: {code['size']} bytes of code, {whole // 1024} KB in the game, {len(moves)} addresses to fill in")


main(*sys.argv[1:3])
