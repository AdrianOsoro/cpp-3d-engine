#!/usr/bin/env python3
"""Writes crate.gltf, a wooden crate of our own with a picture on it: planks in a frame, an arrow that points up and the letters UP, so that
a picture that is turned or mirrored is seen at once. The test of models in the lab converts and shows it.

Run it only to change the crate: python3 make_crate.py
"""
import base64
import json
import pathlib
import struct
import zlib

EDGE = 256
LETTERS = {"U": ["#..#", "#..#", "#..#", "#..#", "####"], "P": ["####", "#..#", "####", "#...", "#..."]}


def chance(*numbers):
    return zlib.crc32(struct.pack(f"<{len(numbers)}i", *numbers)) / 2**32


def stencil(x, y):
    if 104 <= x < 152 and 48 <= y < 84:  # the head of the arrow
        return abs(x - 127.5) < (y - 48) * 2 / 3
    if 118 <= x < 138 and 84 <= y < 132:
        return True
    if 148 <= y < 208:
        for left, letter in ((72, "U"), (136, "P")):
            if left <= x < left + 48:
                return LETTERS[letter][(y - 148) // 12][(x - left) // 12] == "#"
    return False


def point(x, y):
    from_edge = min(x, y, EDGE - 1 - x, EDGE - 1 - y)
    framed = from_edge < 28
    along, across = (y, x) if framed and min(x, EDGE - 1 - x) < min(y, EDGE - 1 - y) else (x, y)
    if from_edge in (28, 29) or (not framed and across % 40 < 2):
        return (52, 34, 20)
    bright = 0.86 + 0.14 * chance(across // 2, along // 64) + (0.06 if framed else 0.1 * chance(across // 40))
    colour = (150, 112, 74) if framed else (178, 138, 96)
    if stencil(x, y):
        colour = (44, 40, 38)
    return tuple(min(255, int(c * bright)) for c in colour)


def png():
    rows = b"".join(b"\0" + bytes(c for x in range(EDGE) for c in point(x, y)) for y in range(EDGE))
    chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", EDGE, EDGE, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


places, normals, on_picture, triangles = [], [], [], []
# Of each side: where it looks, where the picture's right is, and where its up is. +z is the front in glTF.
for out, right, up in (((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((1, 0, 0), (0, 0, -1), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
                       ((-1, 0, 0), (0, 0, 1), (0, 1, 0)), ((0, 1, 0), (1, 0, 0), (0, 0, -1)), ((0, -1, 0), (1, 0, 0), (0, 0, 1))):
    first = len(places)
    for u, v in ((0, 0), (0, 1), (1, 1), (1, 0)):
        places.append(tuple(0.4 * (out[k] + right[k] * (2 * u - 1) + up[k] * (1 - 2 * v)) + (0.4 if k == 1 else 0) for k in range(3)))
        normals.append(out)
        on_picture.append((u, v))
    triangles += [first, first + 1, first + 2, first, first + 2, first + 3]

data, views, accessors = b"", [], []


def add(values):
    global data
    views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(values)})
    data += values + b"\0" * (-len(values) % 4)
    return len(views) - 1


def numbers(rows, kind, extra={}):
    accessors.append({"bufferView": add(b"".join(struct.pack(f"<{len(r)}f", *r) for r in rows)), "componentType": 5126, "count": len(rows), "type": kind, **extra})
    return len(accessors) - 1


rounded = lambda value: struct.unpack("f", struct.pack("f", value))[0]
bounds = {name: [rounded(of(p[k] for p in places)) for k in range(3)] for name, of in (("min", min), ("max", max))}
attributes = {"POSITION": numbers(places, "VEC3", bounds), "NORMAL": numbers(normals, "VEC3"), "TEXCOORD_0": numbers(on_picture, "VEC2")}
accessors.append({"bufferView": add(struct.pack(f"<{len(triangles)}H", *triangles)), "componentType": 5123, "count": len(triangles), "type": "SCALAR"})
model = {
    "asset": {"version": "2.0", "generator": "make_crate.py"},
    "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "crate", "mesh": 0}],
    "meshes": [{"name": "crate", "primitives": [{"attributes": attributes, "indices": len(accessors) - 1, "material": 0}]}],
    "materials": [{"name": "planks", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0, "roughnessFactor": 0.7}}],
    "textures": [{"source": 0}], "images": [{"bufferView": add(png()), "mimeType": "image/png"}],
    "accessors": accessors, "bufferViews": views,
}
model["buffers"] = [{"byteLength": len(data), "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}]
pathlib.Path(__file__).with_name("crate.gltf").write_text(json.dumps(model, separators=(",", ":")) + "\n")
