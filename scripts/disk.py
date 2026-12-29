#!/usr/bin/env python3
"""Tells what takes the space in a region file of a stopped server: disk.py FILE.mca...

Each part's share is how much smaller the packed chunk gets without it, so the shares do not add up exactly.
"""
import struct
import sys
import zlib
from collections import Counter

SIZES = {1: 1, 2: 2, 3: 4, 4: 8, 5: 4, 6: 8}


def skip(data, at, kind):
    """The position after a value of this kind."""
    if kind in SIZES:
        return at + SIZES[kind]
    if kind == 8:
        return at + 2 + struct.unpack_from(">H", data, at)[0]
    if kind in (7, 11, 12):
        return at + 4 + struct.unpack_from(">i", data, at)[0] * {7: 1, 11: 4, 12: 8}[kind]
    if kind == 9:
        inner, count = data[at], struct.unpack_from(">i", data, at + 1)[0]
        at += 5
        for _ in range(count):
            at = skip(data, at, inner)
        return at
    for _, _, _, end in fields(data, at):
        at = end
    return at + 1


def fields(data, at):
    """Name, kind, start of the value and its end, for everything in a compound."""
    while data[at]:
        kind, length = data[at], struct.unpack_from(">H", data, at + 1)[0]
        name, start = data[at + 3:at + 3 + length].decode(), at + 3 + length
        at = skip(data, start, kind)
        yield name, kind, start, at


def without(data, pieces):
    out, last = [], 0
    for start, end in sorted(pieces):
        out.append(data[last:start])
        last = end
    return b"".join(out) + data[last:]


def parts_of(data):
    """Where each part lies in a chunk, and how many sections the chunk has."""
    parts, sections = {}, 0
    begin = 3 + struct.unpack_from(">H", data, 1)[0]
    for name, _, start, end in fields(data, begin):
        if name != "sections":
            parts.setdefault(name, []).append((start - 3 - len(name), end))
            continue
        sections, at = struct.unpack_from(">i", data, start + 1)[0], start + 5
        for _ in range(sections):
            for inner, _, inner_start, inner_end in fields(data, at):
                parts.setdefault("sections/" + inner, []).append((inner_start - 3 - len(inner), inner_end))
                at = inner_end
            at += 1
    return parts, sections


def report(path):
    with open(path, "rb") as opened:
        file = opened.read()
    saved, raw = Counter(), Counter()
    packed = chunks = looked = sections = sectors = 0
    for i in range(1024):
        place = struct.unpack_from(">I", file, i * 4)[0]
        if not place:
            continue
        at = (place >> 8) * 4096
        length, how = struct.unpack_from(">IB", file, at)
        chunks, packed, sectors = chunks + 1, packed + length, sectors + (place & 255)
        if how != 2 or i % 7:
            continue  # one chunk in seven is enough to judge by
        data = zlib.decompress(file[at + 5:at + 4 + length])
        parts, count = parts_of(data)
        looked, sections = looked + 1, sections + count
        full = len(zlib.compress(data, 6))
        for name, pieces in parts.items():
            saved[name] += full - len(zlib.compress(without(data, pieces), 6))
            raw[name] += sum(b - a for a, b in pieces)
    print(f"{path}: {len(file) / 1e6:.2f} MB, {chunks} chunks, on average {packed / max(1, chunks):.0f} bytes in "
          f"{sectors / max(1, chunks):.2f} sectors of 4096, {sections / max(1, looked):.0f} sections")
    for name, size in saved.most_common(7):
        print(f"  {name}: {size / looked:.0f} bytes packed, {raw[name] / looked:.0f} unpacked")


if __name__ == "__main__":
    for each in sys.argv[1:]:
        report(each)
