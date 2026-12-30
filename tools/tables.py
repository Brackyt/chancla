#!/usr/bin/env python3
"""data/*.tsv -> tables.h: the lists of the menu, small enough to travel with it. No pointers inside, so nothing to fill in."""
import csv
import sys
from pathlib import Path

folder, target = Path(sys.argv[1]), Path(sys.argv[2])
pool, places = bytearray(b"\0"), {"": 0}


def text(s):
    s = "" if s == "-" else s.encode("ascii", "replace").decode().strip()
    if s not in places:
        places[s] = len(pool)
        pool.extend(s.encode() + b"\0")
    return places[s]


def rows(name):
    with open(folder / f"{name}.tsv", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def number(s):
    return 0 if s in ("-", "") else int(s, 0)


def table(name, data, groups, group_of, make_of=None, order=True):
    """data: (key, picture, name, second, group, make)"""
    index = {g: i for i, g in enumerate(groups)}
    makes = sorted({make_of(d) for d in data} - {"-", ""}) if make_of else []
    if order:
        data = sorted(data, key=lambda d: (index[group_of(d)], d["name"].lower()))
    out = [f"inline constexpr Entry {name}Rows[] = {{"]
    for d in data:
        make = makes.index(make_of(d)) + 1 if make_of and make_of(d) not in ("-", "") else 0
        out.append(f"{{{d['key']:#x}ull,{d['picture']:#x}ull,{text(d['name'])},{text(d['second'])},{index[group_of(d)]},{make}}},")
    out.append("};")
    out.append(f"inline constexpr uint32_t {name}Groups[] = {{" + ",".join(str(text(g)) for g in groups) + "};")
    out.append(f"inline constexpr uint32_t {name}Makes[] = {{" + ",".join(str(text(m)) for m in ["Others"] + makes) + "};")
    return out, data


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


body = []
VEHICLES = ["Super", "Sports", "Muscle", "Coupe", "Sedan", "Compact", "SUV", "Pickup", "Off-road", "Van", "Truck", "Motorcycle", "Bicycle", "Boat", "Plane",
            "Helicopter", "Emergency", "Military", "Service", "Trailer", "Train"]
cars = []
for r in rows("vehicles"):
    second = " ".join(x for x in (r["make"] if r["make"] != "-" else "", f"'{r['year']}" if r["year"] != "-" else "") if x)
    cars.append(dict(key=number(r["key"]), picture=number(r["picture"]), name=r["name"], second=second, group=r["class"], make=r["make"]))
body += table("vehicle", cars, VEHICLES, lambda d: d["group"], lambda d: d["make"])[0]

ORDER = ["Pistols", "SMGs", "Rifles", "Shotguns", "Snipers", "Heavy", "Thrown", "Melee", "Gear"]
guns = [dict(key=number(r["id"]), picture=number(r["picture"]), name=r["name"], shape=r["shape"], second=r["kind"], group=r["class"], ammo=number(r["ammo"])) for r in rows("weapons")]
body += table("weapon", guns, ORDER, lambda d: d["group"], lambda d: "square" if d["shape"] == "square" else "-")[0]

PEOPLE = ["Main cast", "Story", "Beach", "City", "Workers", "Gangs", "Police and services", "Encounters", "Missions", "Arcade", "Animals"]
people = []
for r in rows("people"):
    second = r["detail"] if r["detail"] not in ("-", r["group"]) else r["group"]
    people.append(dict(key=number(r["key"]), picture=0, name=r["name"], second=second, group=r["group"]))
body += table("people", people, PEOPLE, lambda d: d["group"])[0]

OBJECTS = ["Ramps", "Fun", "Racing", "Beach and pool", "Street", "Barriers", "Containers", "Explosives", "Food", "Drinks", "Furniture", "Kitchen and bath", "Electronics",
           "Lights", "Doors and windows", "Fences and gates", "Signs", "Papers and cards", "Garden and farm", "Buildings and roofs", "Medical and drugs", "Weapons and ammo",
           "Valuables", "Clothes", "Towing", "Work and industry", "Wrecks and vehicles", "Rubbish", "Everything else"]
things = [dict(key=number(r["key"]), picture=0, name=r["display"], second=r["group"], group=r["group"]) for r in rows("objects")]
body += table("object", things, OBJECTS, lambda d: d["group"])[0]

PLACES = ["Landmarks", "Towns", "Beaches", "Heights and jumps", "Bars and clubs", "Shops", "Airports", "Stations", "Restricted", "Ships", "Water", "Under water", "Nature",
          "Interiors"]
spots = [dict(key=joaat(r["group"] + "/" + r["name"] + "/" + r["x"] + "/" + r["y"]), picture=0, name=r["name"], second=r["group"], group=r["group"], at=(r["x"], r["y"], r["z"])) for r in rows("places")]
out, spots = table("place", spots, PLACES, lambda d: d["group"])
body += out
body.append("inline constexpr float placeAt[][3] = {" + ",".join("{" + ",".join(f"{float(v)}f" for v in d["at"]) + "}" for d in spots) + "};")

MOVES = ["Dances", "Standing around", "At a wall", "Sitting", "Lying", "Sport", "At work"]
acts = [dict(key=number(r["key"]), picture=0, name=r["name"], second=r["group"], group=r["group"]) for r in rows("moves")]
body += table("move", acts, MOVES, lambda d: d["group"])[0]

KINDS = ["Hats and caps", "Helmets", "Glasses", "Masks", "Headphones", "Hairstyles", "Hair colour", "Facial hair", "Beard and brow colour", "Eyebrows", "Make-up", "T-shirts and tops", "Shirts", "Sweatshirts",
         "Hoodies", "Jackets and coats", "Bras and bikini tops", "Trousers", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms", "Shoes", "Dresses and jumpsuits", "Swimsuits", "Overalls", "Uniforms",
         "Body armour", "Watches", "Bracelets", "Necklaces", "Earrings and piercings", "Grillz", "Nails", "Tattoos", "More"]
pieces = [dict(key=number(r["key"]), picture=0, name=r["name"], second=r["colour"], group=r["kind"], make=r["for"]) for r in rows("pieces")]
body += table("piece", sorted(pieces, key=lambda d: (d["name"].lower(), d["make"], d["second"].lower())), KINDS, lambda d: d["group"], lambda d: d["make"])[0]

wear = [(number(r["key"]), text(r["name"])) for r in sorted(rows("outfits"), key=lambda r: r["name"].lower())]
body.append("struct Outfit { uint32_t key, name; };")
body.append("inline constexpr Outfit outfitRows[] = {" + ",".join(f"{{{k:#x},{n}}}" for k, n in wear) + "};")

parts = sorted((number(r["key"]), text(r["name"])) for r in rows("parts"))
body.append("inline constexpr Outfit partRows[] = {" + ",".join(f"{{{k:#x},{n}}}" for k, n in parts) + "}; // in the order of their keys")

for data in (cars, guns, people, things, spots, acts, pieces):
    keys = [d["key"] for d in data]
    if len(set(keys)) != len(keys):
        sys.exit("tables: a key is there twice")

numbers = ",".join(map(str, pool))
target.write_text("// Made by tools/tables.py. Do not edit.\n#pragma once\n#include <stdint.h>\nnamespace chancla::tables {\n"
                  "struct Entry { uint64_t key, picture; uint32_t name, second; uint16_t group, make; };\n"
                  + "\n".join(body) + f"\ninline constexpr char pool[] = {{{numbers}}};\n}}\n")
print(f"tables: {len(cars)} vehicles, {len(guns)} weapons, {len(people)} people, {len(things)} objects, {len(spots)} places, {len(wear)} outfits, {len(acts)} animations, {len(pieces)} pieces to wear, {len(parts)} names of vehicle parts, {len(pool) // 1024} KB of names")
