"""Tyres. A smooth body from the lathe with the rings of its wall, and on it a tread of separate blocks: a pattern laid out flat, repeated round the wheel and
rolled on to the body, over the shoulder too. Patterns were drawn after photographs of the tyres that the cars are sold on."""
import numpy as np

from panels import MATERIALS, keep, turned  # noqa: F401

DEEP = 0.0085  # how high new blocks stand


class Tread:
    """`blocks`: each a list of rows from one side of it to the other, a row being (how far across, [places along]), in millimetres. `cuts`: fine lines on them."""

    def __init__(self, pitch, blocks, cuts):
        self.pitch, self.blocks, self.cuts = pitch, blocks, cuts


def sheared(rows, by, along=0.0):
    return [[(a, s + along + by * a) for a, s in row] for row in rows]


def turned_round(rows, pitch):  # the other half of the tread is the first turned by half a circle
    return [[(-a, pitch - s) for a, s in row] for row in rows]


def block(near, far, start, end, bow=0.0, lean=0.0, steps=1):
    """A block from `near` to `far` across and from `start` to `end` along. `bow`: its two sides bend outwards by this in the middle, so that the grooves
    between rows zigzag. `lean`: how much one end is ahead."""
    rows = []
    for k in range(steps + 1):
        a = near + (far - near) * k / steps
        side = -bow if k == 0 else bow if k == steps else 0.0
        rows.append([(a, start + lean * k / steps), (a + side, (start + end) / 2 + lean * k / steps), (a, end + lean * k / steps)])
    return rows


def all_terrain():
    """Slanted blocks in three rows between zigzag grooves, with fine cuts, and deep lugs on both shoulders that reach down the wall by turns."""
    pitch, slant = 46.0, 0.62
    centre = sheared(block(-16, 16, 6.0, 40.0, 4.5), slant)
    between = sheared(block(25, 53, 6.0, 40.0, 4.5), slant, 9.0)
    blocks, cuts = [centre, between, turned_round(between, pitch)], []
    lug = [[(65.0, 8.0), (61.0, 24.0), (65.0, 40.0)], [(78.0, 7.0), (78.0, 24.0), (78.0, 40.0)], [(94.0, 7.5), (94.0, 24.0), (94.0, 38.5)], [(105.0, 8.0), (105.0, 23.5), (105.0, 37.5)], [(114.0, 9.0), (114.0, 23.0), (114.0, 36.5)], [(124.0, 10.0), (124.0, 22.5), (124.0, 35.0)], [(133.0, 12.0), (133.0, 22.0), (133.0, 32.0)]]
    lug = sheared(lug, 0.20, 22.0)
    blocks += [lug, turned_round(lug, pitch)]
    for start, a, b, by, along in ((13.0, -14, 14, slant, 0.0), (24.0, -18, 18, slant, 0.0), (34.0, -14, 14, slant, 0.0), (14.0, 27, 52, slant, 9.0), (24.0, 24, 55, slant, 9.0), (34.0, 27, 52, slant, 9.0), (17.0, 66, 90, 0.20, 22.0), (30.0, 66, 90, 0.20, 22.0)):
        line = [(a + (b - a) * k / 4, start + (1.6 if k % 2 else -1.6)) for k in range(5)]
        line = [(x, s + along + by * x) for x, s in line]
        cuts.append(line)
        if a > 0:
            cuts.append([(-x, pitch - s) for x, s in line])
    return Tread(pitch, blocks, cuts)


class Shape:
    """The body's outer line, by the distance across from the middle of the tread and then down over the shoulder, all in metres."""

    def __init__(self, tyre, wide, wall):
        half = wide / 2
        line = [(0, tyre), (half * 0.45, tyre - 0.0008), (half * 0.72, tyre - 0.0030), (half * 0.84, tyre - 0.0062), (half * 0.915, tyre - 0.0120), (half * 0.957, tyre - 0.0205), (half * 0.975, tyre - 0.0320), *wall]
        fine = np.array(line, float)
        for _ in range(3):
            mid = np.empty((2 * len(fine) - 2, 2))
            mid[0::2], mid[1::2] = fine[:-1] * 0.75 + fine[1:] * 0.25, fine[:-1] * 0.25 + fine[1:] * 0.75
            fine = np.concatenate([fine[:1], mid, fine[-1:]])
        self.line = fine
        self.far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(fine, axis=0), axis=1))])

    def at(self, across):  # place (along the axle, radius) and which way is out
        a = np.abs(across)
        place = np.stack([np.interp(a, self.far, self.line[:, k]) for k in (0, 1)], -1)
        way = np.stack([np.interp(a + 0.001, self.far, self.line[:, k]) - np.interp(np.maximum(a - 0.001, 0), self.far, self.line[:, k]) for k in (0, 1)], -1)
        out = np.stack([-way[..., 1], way[..., 0]], -1)
        out /= np.linalg.norm(out, axis=-1)[..., None]
        sign = np.where(across < 0, -1.0, 1.0)
        return place * np.stack([sign, np.ones_like(sign)], -1), out * np.stack([sign, np.ones_like(sign)], -1)


def tread(name, at, side_, tyre, shape, design):
    """All blocks round the wheel, as one mesh."""
    around = round(2 * np.pi * tyre * 1000 / design.pitch)
    stretch = 2 * np.pi * tyre * 1000 / around / design.pitch
    places, normals, faces = [], [], []

    def put(flat, drop, aside):
        """`flat`: (across, along) in millimetres; `drop`: how far below the blocks' top; `aside`: which way it looks along the tread, or nought."""
        place, out = shape.at(flat[:, 0] / 1000)
        turn = flat[:, 1] * stretch / 1000 / tyre
        place = place - out * drop[:, None]
        spot = np.column_stack([side_ * place[:, 0], place[:, 1] * np.sin(turn), place[:, 1] * np.cos(turn)])
        look = np.column_stack([side_ * out[:, 0], out[:, 1] * np.sin(turn), out[:, 1] * np.cos(turn)])
        across = np.column_stack([side_ * out[:, 1], -out[:, 0] * np.sin(turn), -out[:, 0] * np.cos(turn)])
        along = np.column_stack([np.zeros(len(turn)), np.cos(turn), -np.sin(turn)])
        looks = look * (1 - np.linalg.norm(aside, axis=1))[:, None] + across * aside[:, :1] + along * aside[:, 1:]
        return spot, looks / np.linalg.norm(looks, axis=1)[:, None]

    many = 0
    for rows in design.blocks:
        grid = np.array(rows, float)  # rows x 3 x 2
        n, m = grid.shape[:2]
        rim = [(0, j) for j in range(m)] + [(i, m - 1) for i in range(1, n)] + [(n - 1, j) for j in range(m - 2, -1, -1)] + [(i, 0) for i in range(n - 2, 0, -1)]
        edge = np.array([grid[i, j] for i, j in rim])
        size = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(edge, np.roll(edge, -1, 0)))
        ways = np.roll(edge, -1, 0) - edge
        ways /= np.linalg.norm(ways, axis=1)[:, None]
        out = np.column_stack([ways[:, 1], -ways[:, 0]]) * np.sign(size)
        out = out + np.roll(out, 1, 0)
        out /= np.linalg.norm(out, axis=1)[:, None]
        top = grid.reshape(-1, 2).copy()
        for (i, j), o in zip(rim, out):
            top[i * m + j] -= o * 1.1
        high = np.interp(np.abs(edge[:, 0]), [100, 133], [DEEP, 0.0012])
        spots, looking = zip(put(top, np.zeros(len(top)), np.zeros((len(top), 2))), put(edge, np.full(len(edge), 0.0010), out * 0.75), put(edge + out * 0.6, high, out * 0.98))
        places.append(np.concatenate(spots))
        normals.append(np.concatenate(looking))
        for i in range(n - 1):
            for j in range(m - 1):
                faces.append((many + i * m + j, many + i * m + j + 1, many + (i + 1) * m + j + 1, many + (i + 1) * m + j))
        ring_, first = [many + i * m + j for i, j in rim], many + n * m
        for k in range(len(rim)):
            q = (k + 1) % len(rim)
            faces += [(ring_[k], ring_[q], first + q, first + k), (first + k, first + q, first + len(rim) + q, first + len(rim) + k)]
        many += len(places[-1])
    places, normals = np.concatenate(places), np.concatenate(normals)
    sound = []
    for f in faces:
        a, b, c = (places[f[k]] for k in range(3))
        sound.append(f if np.cross(b - a, c - a) @ normals[list(f)].sum(0) > 0 else f[::-1])
    turns = [np.array([[1, 0, 0], [0, np.cos(t), np.sin(t)], [0, -np.sin(t), np.cos(t)]]).T for t in np.arange(around) * 2 * np.pi / around]
    keep(name, "tyre rubber", np.concatenate([places @ t.T for t in turns]) + at, [tuple(i + k * many for i in f) for k in range(around) for f in sound], np.concatenate([normals @ t.T for t in turns]))
    # The fine cuts are drawn as dark lines just above the blocks.
    places, faces = [], []
    for line in design.cuts:
        line = np.array(line, float)
        first = sum(len(p) for p in places)
        for by in (-0.65, 0.65):
            places.append(put(line + (0, by), np.full(len(line), -0.00015), np.zeros((len(line), 2)))[0])
        faces += [(first + k, first + k + 1, first + len(line) + k + 1, first + len(line) + k) for k in range(len(line) - 1)]
    places, sound = np.concatenate(places), []
    for f in faces:
        a, b, c = (places[f[k]] for k in range(3))
        sound.append(f if np.cross(b - a, c - a) @ ((a + b + c) * (0, 1, 1)) > 0 else f[::-1])
    keep(name + "'s cuts", "dark", np.concatenate([places @ t.T for t in turns]) + at, [tuple(i + k * len(places) for i in f) for k in range(around) for f in sound])


def body(at, side_, tyre, wide, rim):
    """The tyre without its blocks. On its wall: three fine rings below the shoulder, a step to the smooth band with the lettering, a ring by the rim."""
    half = wide / 2
    tall = tyre - rim
    r = lambda part: rim + tall * part  # noqa: E731
    wall = [(half * 0.992, r(0.74)), (half, r(0.62)), (half * 0.998, r(0.50)), (half * 0.985, r(0.34)), (half * 0.950, r(0.16)), (half * 0.900, r(0.03))]
    shape = Shape(tyre, wide, wall)
    fine = shape.line[shape.line[:, 1] > r(0.80)]
    under = np.where(fine[:, 1] > tyre - 0.030, DEEP, np.interp(fine[:, 1], [tyre - 0.045, tyre - 0.030], [0.0, DEEP]))
    _, out = shape.at(np.interp(-fine[:, 1], -shape.line[:, 1], shape.far))
    crown = fine - out * under[:, None]
    flank = shape.line[shape.line[:, 1] <= r(0.80)]
    rows = np.linspace(r(0.79), r(0.03), 90)
    x = np.interp(-rows, -flank[:, 1], flank[:, 0])
    part = (rows - rim) / tall
    for middle in (0.755, 0.725, 0.695):
        x += 0.0011 * np.exp(-(((part - middle) / 0.0065) ** 4))
    x += 0.0012 * (np.clip((part - 0.645) / 0.008, 0, 1) - np.clip((part - 0.795) / 0.004, 0, 1)) * (part < 0.79)
    x += 0.0016 * np.exp(-(((part - 0.095) / 0.030) ** 4))
    outer = np.concatenate([crown, np.column_stack([x, rows])])
    profile = [*(outer[::-1] * (-1, 1)), *outer[1:]]
    turned("tyre", "tyre rubber", at, (side_, 0, 0), profile, 144)
    return shape


def tyre(at, side_, radius, wide, rim, design):
    tread("tread", np.asarray(at, float), side_, radius, body(at, side_, radius, wide, rim), design())
