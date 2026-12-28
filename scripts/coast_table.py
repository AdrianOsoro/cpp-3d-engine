#!/usr/bin/env python3
"""Writes src/real/bush/coast.inc: which squares of about a kilometre are sea, from the SRTM heights (sea is exactly 0 there).

    scripts/coast_table.py data/height > src/real/bush/coast.inc

The landscapes need to know how far the sea is even where a tile does not reach it, and the same from both sides of a border."""
import gzip
import math
import sys
from pathlib import Path

STEP, X0, Z0, WIDE, HIGH = 1024, -420, -470, 900, 760  # blocks, and squares
SIDE = 3601
TURNED, LAT0, LON0 = math.radians(8.0), -37.81785, 144.96715
A, F = 6378137.0, 1 / 298.257223563


def project(lat, lon):  # as src/real/geo.hpp
    n = F / (2 - F)
    e = 2 * math.sqrt(n) / (1 + n)
    la, lo = math.radians(lat), math.radians(lon - 145)
    t = math.sinh(math.atanh(math.sin(la)) - e * math.atanh(e * math.sin(la)))
    xi, eta = math.atan2(t, math.cos(lo)), math.atanh(math.sin(lo) / math.sqrt(1 + t * t))
    a = A / (1 + n) * (1 + n * n / 4 + n**4 / 64)
    alpha = [n / 2 - 2 * n * n / 3 + 5 * n**3 / 16, 13 * n * n / 48 - 3 * n**3 / 5, 61 * n**3 / 240]
    east = eta + sum(c * math.cos(2 * j * xi) * math.sinh(2 * j * eta) for j, c in enumerate(alpha, 1))
    north = xi + sum(c * math.sin(2 * j * xi) * math.cosh(2 * j * eta) for j, c in enumerate(alpha, 1))
    return a * east, -a * north


OX, OZ = project(LAT0, LON0)


def blocks(lat, lon):
    x, z = project(lat, lon)
    e, s = x - OX, z - OZ
    return e * math.cos(TURNED) + s * math.sin(TURNED), s * math.cos(TURNED) - e * math.sin(TURNED)


def degrees(x, z):
    lat, lon = LAT0, LON0
    per = math.pi / 180 * A
    for _ in range(8):
        bx, bz = blocks(lat, lon)
        dx, dz = x - bx, z - bz
        lon += (dx * math.cos(TURNED) - dz * math.sin(TURNED)) / (per * math.cos(math.radians(LAT0)))
        lat -= (dx * math.sin(TURNED) + dz * math.cos(TURNED)) / per
    return lat, lon


def main():
    folder = Path(sys.argv[1])
    files = {}

    def height(lat, lon):
        key = (math.floor(lat), math.floor(lon))
        if key not in files:
            path = folder / f"S{-key[0]:02d}E{key[1]:03d}.hgt.gz"
            files[key] = gzip.open(path).read() if path.exists() else None
        data = files[key]
        if data is None:
            return 0 if lat < -38.5 else 100  # Bass Strait; elsewhere other states' land
        row, col = round((key[0] + 1 - lat) * 3600), round((lon - key[1]) * 3600)
        at = 2 * (row * SIDE + col)
        return int.from_bytes(data[at:at + 2], "big", signed=True)

    print("// Written by scripts/coast_table.py; don't edit. For each row of squares: where sea begins and ends, in turn.")
    print(f"constexpr int kCoastStep = {STEP}, kCoastX = {X0}, kCoastZ = {Z0}, kCoastWide = {WIDE}, kCoastHigh = {HIGH};")
    # The way back is smooth, so work it out coarsely and go straight between.
    every = 20
    corner = {(i, j): degrees((X0 + i * every) * STEP, (Z0 + j * every) * STEP) for i in range(WIDE // every + 2) for j in range(HIGH // every + 2)}

    def place(cx, cz):
        i, j = int(cx // every), int(cz // every)
        u, v = cx / every - i, cz / every - j
        return tuple((corner[i, j][k] * (1 - u) + corner[i + 1, j][k] * u) * (1 - v) + (corner[i, j + 1][k] * (1 - u) + corner[i + 1, j + 1][k] * u) * v for k in (0, 1))

    rows, wet_from = [], None
    for cz in range(HIGH):
        runs, wet = [], False
        for cx in range(WIDE):
            low = sum(height(*place(cx + u, cz + v)) <= 0 for u in (0.2, 0.5, 0.8) for v in (0.2, 0.5, 0.8))
            if (low >= 5) != wet:
                wet = not wet
                runs.append(cx)
        if wet:
            runs.append(WIDE)
        rows.append(runs)
    first = next(i for i, r in enumerate(rows) if r)
    print(f"constexpr int kFirstCoastRow = {first};  // north of it there is no sea")
    print("constexpr std::int16_t kCoastRuns[]{  // each row ends with -1")
    for runs in rows[first:]:
        print("    " + ", ".join(map(str, runs + [-1])) + ",")
    print("};")


main()
