#!/usr/bin/env python3
"""Writes config/block_colours.txt: the average colour of each block's top and side, for the renderer.

usage: block-colours.py PATH/TO/26.3.jar
"""
import io
import json
import sys
import zipfile
from pathlib import Path

from PIL import Image

TOP = ("up", "top", "end", "all", "texture", "cross", "pattern", "plant", "flowerbed", "pane", "wool", "side",
       "lantern", "torch", "crop", "wall", "front", "particle")
SIDE = ("north", "side", "front", "all", "texture", "cross", "wall", "pattern", "plant", "flowerbed", "pane", "wool",
        "lantern", "torch", "crop", "end", "particle")
GRASS, LEAVES, WATER = (145, 189, 89), (119, 171, 47), (63, 118, 228)
TINTS = {"grass_block": GRASS, "short_grass": GRASS, "tall_grass": GRASS, "fern": GRASS, "large_fern": GRASS,
         "bush": GRASS, "sugar_cane": GRASS, "vine": LEAVES, "oak_leaves": LEAVES, "jungle_leaves": LEAVES,
         "acacia_leaves": LEAVES, "dark_oak_leaves": LEAVES, "mangrove_leaves": LEAVES, "lily_pad": (32, 128, 48),
         "spruce_leaves": (97, 153, 97), "birch_leaves": (128, 167, 85), "water": WATER,
         "leaf_litter": (161, 116, 72)}

jar = zipfile.ZipFile(sys.argv[1])
names = set(jar.namelist())


def load(kind, name):
    path = f"assets/minecraft/{kind}/{name.removeprefix('minecraft:')}.json"
    return json.loads(jar.read(path)) if path in names else {}


def first_model(state):
    """The first model named anywhere in a blockstate file; which one hardly matters for an average colour."""
    if isinstance(state, dict):
        if isinstance(state.get("model"), str):
            return state["model"]
        state = list(state.values())
    if isinstance(state, list):
        return next(filter(None, map(first_model, state)), None)
    return None


def textures_of(model):
    chain = {}
    while model:
        data = load("models", model)
        for key, value in data.get("textures", {}).items():
            chain.setdefault(key, value["sprite"] if isinstance(value, dict) else value)
        model = data.get("parent")
    return chain


def average(textures, keys):
    for key in keys:
        name = textures.get(key, "")
        while name.startswith("#"):
            name = textures.get(name[1:], "")
        path = f"assets/minecraft/textures/{name.removeprefix('minecraft:')}.png"
        if name and path in names:
            pixels = Image.open(io.BytesIO(jar.read(path))).convert("RGBA").tobytes()
            solid = [pixels[i:i + 3] for i in range(0, len(pixels), 4) if pixels[i + 3] > 100]
            if solid:
                return tuple(sum(p[c] for p in solid) // len(solid) for c in range(3))
    return None


lines = []
for path in sorted(names):
    if not path.startswith("assets/minecraft/blockstates/"):
        continue
    block = Path(path).stem
    textures = textures_of(first_model(load("blockstates", block)))
    top, side = average(textures, TOP), average(textures, SIDE)
    if block == "water":
        top = side = average({"all": "block/water_still"}, ("all",))
    if block == "lava":
        top = side = average({"all": "block/lava_still"}, ("all",))
    if not top or not side:
        continue
    if block in TINTS:
        top = tuple(a * b // 255 for a, b in zip(top, TINTS[block]))
        if block != "grass_block":
            side = tuple(a * b // 255 for a, b in zip(side, TINTS[block]))
    lines.append(f"{block} {top[0]} {top[1]} {top[2]} {side[0]} {side[1]} {side[2]}")
Path(__file__).resolve().parent.parent.joinpath("config/block_colours.txt").write_text("\n".join(lines) + "\n")
print(len(lines), "blocks")
