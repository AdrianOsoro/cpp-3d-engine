#!/usr/bin/env python3
"""Writes config/block_states.txt: every block's properties, and what the game's own tags say about it.

usage: block-states.py PATH/TO/blocks.json PATH/TO/paper-26.3.jar
blocks.json comes from Minecraft's data generator (java -DbundlerMainClass=net.minecraft.data.Main -jar server.jar --reports).

Each line is: name, flags, then property=value,value... The flags are
  s  stops movement (blocks_motion)            w  washed away by fluids
  r  replaceable: things may fall through it   f  farmland under it stays farmland
  -  none of these
"""
import io
import json
import sys
import zipfile
from pathlib import Path

TAGS = {"blocks_motion": "s", "washed_away_by_fluids": "w", "replaceable": "r", "maintains_farmland": "f"}
FOLDER = "data/minecraft/tags/block/"

jar = zipfile.ZipFile(sys.argv[2])
if not any(name.startswith(FOLDER) for name in jar.namelist()):  # a bundle with the real server inside
    inner = next(name for name in jar.namelist() if name.startswith("META-INF/versions/") and name.endswith(".jar"))
    jar = zipfile.ZipFile(io.BytesIO(jar.read(inner)))


def members(tag):
    found = set()
    for value in json.loads(jar.read(f"{FOLDER}{tag}.json"))["values"]:
        name = value if isinstance(value, str) else value["id"]
        found |= members(name[1:].removeprefix("minecraft:")) if name.startswith("#") else {name.removeprefix("minecraft:")}
    return found


tagged = {letter: members(tag) for tag, letter in TAGS.items()}
lines = []
for full_name, block in sorted(json.loads(Path(sys.argv[1]).read_text()).items()):
    name = full_name.removeprefix("minecraft:")
    flags = "".join(letter for letter, names in tagged.items() if name in names) or "-"
    properties = [f"{key}={','.join(values)}" for key, values in sorted(block.get("properties", {}).items())]
    lines.append(" ".join([name, flags, *properties]))
Path(__file__).parent.parent.joinpath("config/block_states.txt").write_text("\n".join(lines) + "\n")
print(len(lines), "blocks")
