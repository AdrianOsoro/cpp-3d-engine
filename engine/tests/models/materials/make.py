#!/usr/bin/env python3
"""Writes the small models beside it, each of which shows one thing that a glTF material can say: python3 engine/tests/models/materials/make.py
They ask what Khronos's sample models ask; nothing in them is from there. tests/gltf_maps_test.cpp says what has to come out of each.
In glTF the front looks to +z, x goes to the right as seen from the front, and a picture's numbers go to the right and down."""
import json
import math
import pathlib
import struct
import zlib

HERE = pathlib.Path(__file__).parent
FLOAT, BYTE, SHORT = 5126, 5121, 5123
LETTER = {FLOAT: "f", BYTE: "B", SHORT: "H"}
KIND = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}
REPEATS, MIRRORED, ENDS = 10497, 33648, 33071


def png(width, height, colour_at):
    rows = b"".join(b"\0" + b"".join(bytes(colour_at(x, y)) for x in range(width)) for y in range(height))

    def piece(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

    return b"\x89PNG\r\n\x1a\n" + piece(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) + piece(b"IDAT", zlib.compress(rows, 9)) + piece(b"IEND", b"")


class Model:
    def __init__(self):
        self.data = b""
        self.json = {"asset": {"version": "2.0", "generator": "make.py of this folder"}, "scene": 0, "scenes": [{"nodes": []}]}
        self.used = set()

    def add(self, what, one):
        self.json.setdefault(what, []).append(one)
        return len(self.json[what]) - 1

    def view(self, data):
        self.data += b"\0" * (-len(self.data) % 4)
        at = self.add("bufferViews", {"buffer": 0, "byteOffset": len(self.data), "byteLength": len(data)})
        self.data += data
        return at

    def numbers(self, rows, kind=FLOAT, shares=False):
        wide = len(rows[0])
        each = b"".join(struct.pack("<" + LETTER[kind] * wide, *row) for row in rows)
        if kind != FLOAT and wide > 1 and struct.calcsize(LETTER[kind] * wide) % 4:
            raise ValueError("each corner has to begin at a multiple of four bytes")
        out = {"bufferView": self.view(each), "componentType": kind, "count": len(rows), "type": KIND[wide]}
        if shares:
            out["normalized"] = True
        if wide == 3 and kind == FLOAT:
            out["min"], out["max"] = [min(r[i] for r in rows) for i in range(3)], [max(r[i] for r in rows) for i in range(3)]
        return self.add("accessors", out)

    def picture(self, file, across=REPEATS, down=REPEATS, image=None):
        if image is None:
            image = self.add("images", {"bufferView": self.view(file), "mimeType": "image/png"})
        sampler = self.add("samplers", {"wrapS": across, "wrapT": down})
        return self.add("textures", {"source": image, "sampler": sampler}), image

    def material(self, name, **what):
        self.used.update(what.get("extensions", {}))
        if "KHR_texture_transform" in json.dumps(what):
            self.used.add("KHR_texture_transform")
        return self.add("materials", {"name": name, **what})

    def show(self, material, mesh, at=(0, 0, 0)):
        attributes, triangles = mesh
        mesh = self.add("meshes", {"primitives": [{"attributes": attributes, "indices": triangles, "material": material}]})
        self.json["scenes"][0]["nodes"].append(self.add("nodes", {"name": self.json["materials"][material]["name"], "mesh": mesh, "translation": list(at)}))

    def square(self, places=((0, 1), (1, 1), (1, 0), (0, 0)), tangents=None, **more):
        """One metre each way, upright, looks to +z. `places`: on the picture, from the lower left corner anticlockwise."""
        attributes = {"POSITION": self.numbers([(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)]), "NORMAL": self.numbers([(0, 0, 1)] * 4), "TEXCOORD_0": self.numbers(places)}
        if tangents:
            attributes["TANGENT"] = self.numbers(tangents)
        attributes.update(more)
        return attributes, self.numbers([(i,) for i in (0, 1, 2, 0, 2, 3)], SHORT)

    def ball(self, radius=0.45, round_it=16, down_it=8):
        normals, places, triangles = [], [], []
        for j in range(down_it + 1):
            for i in range(round_it + 1):
                a, b = 2 * math.pi * i / round_it, math.pi * j / down_it
                normals.append((math.sin(b) * math.sin(a), math.cos(b), math.sin(b) * math.cos(a)))
                places.append((i / round_it, j / down_it))
        for j in range(down_it):
            for i in range(round_it):
                a, b = j * (round_it + 1) + i, (j + 1) * (round_it + 1) + i
                triangles += ([a, b, b + 1] if j < down_it - 1 else []) + ([a, b + 1, a + 1] if j > 0 else [])
        attributes = {"POSITION": self.numbers([tuple(radius * x for x in n) for n in normals]), "NORMAL": self.numbers(normals), "TEXCOORD_0": self.numbers(places)}
        return attributes, self.numbers([(i,) for i in triangles], SHORT)

    def write(self, name):
        if self.used:
            self.json["extensionsUsed"] = sorted(self.used)
        self.data += b"\0" * (-len(self.data) % 4)
        self.json["buffers"] = [{"byteLength": len(self.data)}]
        text = json.dumps(self.json, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        file = struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(self.data)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(self.data), b"BIN\0") + self.data
        (HERE / name).write_bytes(file)
        print(f"{name}: {len(file)} bytes")


def moved(index, **how):
    return {"index": index, "extensions": {"KHR_texture_transform": how}}


def arrow(x, y):
    """16 by 16, other on all four sides: an arrow up, red on the left and green on the right, a blue line at the top and a yellow one at the bottom."""
    if y == 0 or y == 15:
        return (40, 60, 220, 255) if y == 0 else (230, 210, 40, 255)
    if abs(x - 7.5) < (y - 1 if y < 8 else 2):
        return (245, 245, 245, 255)
    return (200, 50, 40, 255) if x < 8 else (40, 150, 60, 255)


def studs(x, y, edge=32):
    """A round stud in the middle: where it looks as red, green and blue, green up."""
    right, up = (x + 0.5) / edge * 2 - 1, 1 - (y + 0.5) / edge * 2
    far = math.hypot(right, up) / 0.8
    if far >= 1:
        right = up = 0
    out = math.sqrt(1 - min(right * right + up * up, 0.99))
    return tuple(round(127.5 + 127.5 * n) for n in (right, up, out)) + (255,)


def rough_metal():
    model = Model()
    ball = model.ball()
    for row, metal in enumerate((0, 1)):
        for i in range(5):
            model.show(model.material(f"rough {i / 4} metal {metal}", pbrMetallicRoughness={"baseColorFactor": [0.9, 0.6, 0.3, 1], "roughnessFactor": i / 4, "metallicFactor": metal}), ball, (i, row, 0))
    # The same numbers once more, from one picture of five by two points: green is rough, blue is metal. Red is shade, and here that is the same picture.
    picture, _ = model.picture(png(5, 2, lambda x, y: (255 - 20 * x, round(x / 4 * 255), 255 * y, 255)), ENDS, ENDS)
    everywhere = dict(pbrMetallicRoughness={"baseColorFactor": [0.9, 0.6, 0.3, 1], "metallicRoughnessTexture": {"index": picture}}, occlusionTexture={"index": picture, "strength": 0.5})
    model.show(model.material("all in one picture", **everywhere), model.square(), (1.5, 2, 0))
    model.write("rough_metal.glb")


def normals():
    model = Model()
    picture, _ = model.picture(png(32, 32, studs))
    look = dict(pbrMetallicRoughness={"baseColorFactor": [0.6, 0.6, 0.6, 1], "roughnessFactor": 0.4, "metallicFactor": 0})
    plain = model.material("plain", normalTexture={"index": picture}, **look)
    mirrored = ((1, 1), (0, 1), (0, 0), (1, 0))
    turned = ((1, 1), (1, 0), (0, 0), (0, 1))
    model.show(plain, model.square())
    model.show(model.material("mirrored", normalTexture={"index": picture}, **look), model.square(mirrored), (1.1, 0, 0))
    model.show(model.material("turned", normalTexture={"index": picture}, **look), model.square(turned), (2.2, 0, 0))
    model.show(model.material("half as steep", normalTexture={"index": picture, "scale": 0.5}, **look), model.square(), (3.3, 0, 0))
    # The same with directions from the file. Their fourth number says which way up is: 1 if cross(normal, tangent) is up on the picture.
    model.show(model.material("directions of the file", normalTexture={"index": picture}, **look), model.square(mirrored, tangents=[(-1, 0, 0, -1)] * 4), (1.1, 1.1, 0))
    # A car's two halves: the picture goes from the middle line to both sides, and the corners on that line are shared.
    attributes = {"POSITION": model.numbers([(-1, 0, 0), (0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0), (-1, 1, 0)]), "NORMAL": model.numbers([(0, 0, 1)] * 6),
                  "TEXCOORD_0": model.numbers([(1, 1), (0, 1), (1, 1), (1, 0), (0, 0), (1, 0)])}
    model.show(model.material("two halves", normalTexture={"index": picture}, **look), (attributes, model.numbers([(i,) for i in (0, 1, 4, 0, 4, 5, 1, 2, 3, 1, 3, 4)], SHORT)), (3.2, 1.1, 0))
    model.write("normals.glb")


def transforms():
    model = Model()
    colours, image = model.picture(png(16, 16, arrow))
    other, _ = model.picture(png(2, 2, lambda x, y: (255, 60 + 190 * x, 250 * y, 255)))

    def coloured(**more):
        return dict(pbrMetallicRoughness={"metallicFactor": 0, **more})

    ways = [("as it is", {}), ("moved", dict(offset=[0.5, 0.25])), ("turned", dict(rotation=math.pi / 6)), ("half as large", dict(scale=[2, 2])), ("all three", dict(offset=[-0.2, -0.1], rotation=0.3, scale=[1.5, 1.5]))]
    square = model.square()
    for i, (name, how) in enumerate(ways):
        model.show(model.material(name, **coloured(baseColorTexture=moved(colours, **how) if how else {"index": colours})), square, (1.1 * i, 0, 0))
    # Two pictures on one surface, each in a way of its own, and both moved.
    model.show(model.material("two ways", **coloured(baseColorTexture=moved(colours, scale=[2, 2]), metallicRoughnessTexture=moved(other, offset=[0.5, 0], rotation=math.pi / 2))), square, (0, 1.1, 0))
    # The second set of places, named by the texture, and once more by the transform, which counts more.
    both = model.square(TEXCOORD_1=model.numbers([(0, 0.5), (0.5, 0.5), (0.5, 0), (0, 0)]))
    model.show(model.material("second set", **coloured(baseColorTexture={"index": colours}), occlusionTexture={"index": other, "texCoord": 1, "strength": 0.75}), both, (1.1, 1.1, 0))
    model.show(model.material("second set by the transform", **coloured(baseColorTexture=moved(colours, texCoord=1, offset=[0.25, 0]))), both, (2.2, 1.1, 0))
    # A third one that says the same as the first is no third one.
    copied = dict(both[0], TEXCOORD_2=model.numbers([(0, 1), (1, 1), (1, 0), (0, 0)]))
    model.show(model.material("copied set", **coloured(baseColorTexture={"index": colours, "texCoord": 2}, metallicRoughnessTexture={"index": other, "texCoord": 1})), (copied, both[1]), (3.3, 1.1, 0))
    model.write("transforms.glb")


def edges():
    model = Model()
    square, image = model.square(((-1, 2), (2, 2), (2, -1), (-1, -1))), None
    for i, across in enumerate((REPEATS, MIRRORED, ENDS)):
        for j, down in enumerate((REPEATS, MIRRORED, ENDS)):
            picture, image = model.picture(png(16, 16, arrow), across, down, image)
            names = {REPEATS: "repeats", MIRRORED: "mirrored", ENDS: "ends"}
            model.show(model.material(f"{names[across]}, {names[down]}", pbrMetallicRoughness={"baseColorTexture": {"index": picture}, "metallicFactor": 0}), square, (1.1 * i, 1.1 * j, 0))
    model.write("edges.glb")


def glow():
    model = Model()
    square = model.square()
    for i, strength in enumerate((1, 2, 4, 8)):
        more = {"extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": strength}}} if strength > 1 else {}
        model.show(model.material(f"strength {strength}", pbrMetallicRoughness={"baseColorFactor": [0, 0, 0, 1]}, emissiveFactor=[0.2, 0.6, 1], **more), square, (1.1 * i, 0, 0))
    picture, _ = model.picture(png(16, 16, lambda x, y: (255, 200, 120, 255) if 4 <= x < 12 and 6 <= y < 10 else (0, 0, 0, 255)))
    model.show(model.material("a small screen", pbrMetallicRoughness={"baseColorFactor": [0.2, 0.2, 0.2, 1], "metallicFactor": 0}, emissiveFactor=[1, 1, 1], emissiveTexture={"index": picture}, extensions={"KHR_materials_emissive_strength": {"emissiveStrength": 4}}), square, (0, 1.1, 0))
    model.write("glow.glb")


def alpha():
    model = Model()
    picture, _ = model.picture(png(32, 4, lambda x, y: (230, 120, 30, round(x / 31 * 255))), ENDS, ENDS)
    square = model.square()
    ways = [("solid", {}), ("cut at a quarter", dict(alphaMode="MASK", alphaCutoff=0.25)), ("cut at a half", dict(alphaMode="MASK")), ("cut at three quarters", dict(alphaMode="MASK", alphaCutoff=0.75)), ("mixed", dict(alphaMode="BLEND")), ("half mixed", dict(alphaMode="BLEND"))]
    for i, (name, how) in enumerate(ways):
        model.show(model.material(name, pbrMetallicRoughness={"baseColorTexture": {"index": picture}, "baseColorFactor": [1, 1, 1, 0.5 if name == "half mixed" else 1], "metallicFactor": 0}, **how), square, (1.1 * i, 0, 0))
    model.write("alpha.glb")


def sides():
    model = Model()
    front, back = model.square(), None
    attributes, _ = front
    back = (attributes, model.numbers([(i,) for i in (0, 2, 1, 0, 3, 2)], SHORT))  # the triangles look away, though the normals do not
    for i, both in enumerate((False, True)):
        for j, mesh in enumerate((front, back)):
            model.show(model.material(f"{'both sides' if both else 'one side'}, {'from behind' if j else 'from before'}", pbrMetallicRoughness={"baseColorFactor": [0.2, 0.5, 0.8, 1], "metallicFactor": 0}, doubleSided=both), mesh, (1.1 * i, 1.1 * j, 0))
    model.write("sides.glb")


def corner_colours():
    model = Model()
    picture, _ = model.picture(png(16, 16, arrow))
    plain = dict(pbrMetallicRoughness={"metallicFactor": 0})
    model.show(model.material("three floats", **plain), model.square(COLOR_0=model.numbers([(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 1)])))
    model.show(model.material("four bytes", **plain), model.square(COLOR_0=model.numbers([(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 51)], BYTE, True)), (1.1, 0, 0))
    model.show(model.material("four shorts and a picture", pbrMetallicRoughness={"metallicFactor": 0, "baseColorTexture": {"index": picture}}), model.square(COLOR_0=model.numbers([(65535, 32768, 0, 65535)] * 4, SHORT, True)), (2.2, 0, 0))
    model.write("corner_colours.glb")


def mirrors():
    model = Model()
    ball = model.ball()
    look = dict(pbrMetallicRoughness={"baseColorFactor": [0.05, 0.05, 0.08, 1], "metallicFactor": 0, "roughnessFactor": 0.15})
    ways = [("as most things", {}), ("water", {"KHR_materials_ior": {"ior": 1.33}}), ("diamond", {"KHR_materials_ior": {"ior": 2.42}}), ("not at all", {"KHR_materials_specular": {"specularFactor": 0}}), ("in gold", {"KHR_materials_specular": {"specularColorFactor": [2, 1.4, 0.4]}})]
    for i, (name, how) in enumerate(ways):
        model.show(model.material(name, **look, **({"extensions": how} if how else {})), ball, (i, 0, 0))
    model.write("mirrors.glb")


for write in (rough_metal, normals, transforms, edges, glow, alpha, sides, corner_colours, mirrors):
    write()
