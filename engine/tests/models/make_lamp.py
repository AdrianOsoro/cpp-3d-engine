#!/usr/bin/env python3
"""Writes lamp.gltf, a desk lamp of our own: steel foot, red shade, a bulb that shines, and a switch in front. The test of models in the lab converts and shows it.

Each part is an outline turned round the upright axis. Run it only to change the lamp: python3 make_lamp.py
"""
import base64
import json
import math
import pathlib
import struct

AROUND = 32


def turned(outline, forward):
    """Corners and triangles of an outline [(radius, height), ...], given from below upwards along its outer side, moved to the front."""
    places, normals, triangles = [], [], []
    for (r0, y0), (r1, y1) in zip(outline, outline[1:]):
        length = math.hypot(r1 - r0, y1 - y0)
        out, up = (y1 - y0) / length, (r0 - r1) / length
        first = len(places)
        for i in range(AROUND + 1):
            c, s = math.cos(2 * math.pi * i / AROUND), math.sin(2 * math.pi * i / AROUND)
            for r, y in ((r0, y0), (r1, y1)):
                places.append((r * c, y, r * s + forward))
                normals.append((out * c, up, out * s))
        for i in range(AROUND):
            a = first + 2 * i
            if r0 > 0:
                triangles.append((a, a + 1, a + 2))
            if r1 > 0:
                triangles.append((a + 2, a + 1, a + 3))
    return places, normals, triangles


def bulb(radius, height, parts=12):
    return [(radius * math.sin(math.pi * i / parts) if 0 < i < parts else 0.0, height - radius * math.cos(math.pi * i / parts)) for i in range(parts + 1)]


PARTS = [
    ("steel", [(0.0, 0.0), (0.11, 0.0), (0.11, 0.015), (0.03, 0.03), (0.01, 0.05), (0.01, 0.36), (0.0, 0.36)], 0),
    ("red shade", [(0.15, 0.27), (0.08, 0.41), (0.075, 0.41), (0.145, 0.27), (0.15, 0.27)], 0),
    ("bulb", bulb(0.05, 0.37), 0),
    ("red shade", bulb(0.012, 0.022), 0.08),
]
MATERIALS = [
    {"name": "steel", "pbrMetallicRoughness": {"baseColorFactor": [0.56, 0.57, 0.58, 1], "metallicFactor": 1, "roughnessFactor": 0.3}},
    {"name": "red shade", "pbrMetallicRoughness": {"baseColorFactor": [0.55, 0.03, 0.02, 1], "metallicFactor": 0, "roughnessFactor": 0.35}},
    {"name": "bulb", "pbrMetallicRoughness": {"baseColorFactor": [0, 0, 0, 1], "metallicFactor": 0, "roughnessFactor": 1}, "emissiveFactor": [1, 0.72, 0.36]},
]

data, views, accessors, primitives = b"", [], [], []


def add(values, kind, component, count, extra):
    global data
    views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(values)})
    accessors.append({"bufferView": len(views) - 1, "componentType": component, "count": count, "type": kind, **extra})
    data += values + b"\0" * (-len(values) % 4)
    return len(accessors) - 1


for name, outline, forward in PARTS:
    places, normals, triangles = turned(outline, forward)
    bounds = {"min": [struct.unpack("f", struct.pack("f", min(p[k] for p in places)))[0] for k in range(3)], "max": [struct.unpack("f", struct.pack("f", max(p[k] for p in places)))[0] for k in range(3)]}
    primitives.append({
        "attributes": {
            "POSITION": add(b"".join(struct.pack("<3f", *p) for p in places), "VEC3", 5126, len(places), bounds),
            "NORMAL": add(b"".join(struct.pack("<3f", *n) for n in normals), "VEC3", 5126, len(normals), {}),
        },
        "indices": add(b"".join(struct.pack("<3H", *t) for t in triangles), "SCALAR", 5123, 3 * len(triangles), {}),
        "material": next(i for i, m in enumerate(MATERIALS) if m["name"] == name),
    })
model = {
    "asset": {"version": "2.0", "generator": "make_lamp.py"},
    "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "lamp", "mesh": 0}],
    "meshes": [{"name": "lamp", "primitives": primitives}], "materials": MATERIALS,
    "accessors": accessors, "bufferViews": views,
    "buffers": [{"byteLength": len(data), "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}],
}
pathlib.Path(__file__).with_name("lamp.gltf").write_text(json.dumps(model, separators=(",", ":")) + "\n")
