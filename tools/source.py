#!/usr/bin/env python3
"""source.py VERSION DATE FOLDER: writes payloads.json, the list that PS5 Payload Manager reads, for a release that is out.
FOLDER has the very files of that release: their numbers go into the list, and Payload Manager compares them."""
import hashlib
import json
import sys
from pathlib import Path

version, date, folder = sys.argv[1], sys.argv[2], Path(sys.argv[3])
page = "https://github.com/Brackyt/chancla"
files = [("chancla", "Chancla", "chancla.elf", "Mod menu for the story mode of GTA VI. Start it before or after the game, then R1 + D-pad Down."),
         ("chancla-leave", "Chancla: take it out", "chancla-leave.elf", "Takes a running Chancla out of the game again.")]
payloads = []
for id_, name, file, text in files:
    payloads.append({
        "id": id_, "name": name, "filename": f"{Path(file).stem}_v{version}.elf", "url": f"{page}/releases/download/v{version}/{file}", "description": text, "version": f"v{version}",
        "last_update": date, "category": "Games", "checksum": hashlib.sha256((folder / file).read_bytes()).hexdigest(), "author": "Brackyt",
        "details_url": "https://raw.githubusercontent.com/Brackyt/chancla/main/README.md", "source": page,
    })
target = Path(__file__).resolve().parent.parent / "payloads.json"
target.write_text(json.dumps({"name": "Chancla", "payloads": payloads}, indent=2) + "\n")
print(target.name, version)
