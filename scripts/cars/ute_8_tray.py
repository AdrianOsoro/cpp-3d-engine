"""The rounder ute's tub: its sides, tailgate, lamps, bumper, and the bar behind the cab."""
import numpy as np

from lettering import word
from panels import box, grown, loft, panel, ring, rounded, smooth, sweep, turned
from ute_8_nose import LEFT, houses
from ute_8_skin import AXLES, GAP, side, tail, u_behind

HIND = (0, 1, 0)
FRONT, FLOOR, HIGH, GATE = 2.518, 0.865, 1.305, 0.655  # the tub's fore end, floor and edge; half the tailgate
ARCH = [(2.585, 0.500), (2.605, 0.600), (2.665, 0.735), (2.790, 0.862), (2.965, 0.925), (3.165, 0.925), (3.330, 0.862), (3.440, 0.735), (3.495, 0.560)]
ROUND = smooth(ARCH)


def lamp_line():  # (u, z)
    inner = float(u_behind(GATE)) - 0.002
    return rounded([(4.030, 0.884), (inner, 0.884), (inner, 1.236), (4.128, 1.236), (4.060, 1.095), (3.968, 0.958), (3.958, 0.915)], [0.04, 0.012, 0.012, 0.03, 0.2, 0.05, 0.03], 0.015)


def sides():
    inner = float(u_behind(GATE))
    notch = [(inner, 0.8825), (4.030, 0.8825), (3.9565, 0.914), (3.9665, 0.959), (4.0585, 1.096), (4.1265, 1.2375), (inner, 1.2375)]  # for the lamp, see lamp_line()
    line = rounded([(FRONT, 0.450), (2.580, 0.450), *ROUND, (3.520, 0.525), (4.040, 0.575), (float(u_behind(0.72)), 0.600), (inner, 0.700), *notch, (inner, HIGH), (FRONT, HIGH)],
                   [0.02, 0.03, 0.03, *[0.0] * (len(ROUND) - 2), 0.03, 0.03, 0.1, 0.02, 0.01, 0.006, 0.04, 0.03, 0.05, 0.2, 0.03, 0.006, 0.02, 0.02], 0.02)
    panel("tub side", "paint", side, grown(line, -GAP), LEFT, cell=0.020, deep=0.03, mirror=True)
    houses(ROUND, (AXLES, 0.42))
    flap = rounded([(2.700, 1.000), (2.905, 1.000), (2.905, 1.162), (2.700, 1.162)], 0.03)
    panel("fuel flap", "paint", side, flap, LEFT, roll=0.004, deep=0.004, sunk=-0.0022)
    us = np.linspace(FRONT + 0.01, 4.10, 50)
    at = side(np.column_stack([us, np.full(50, HIGH - 0.004)]))
    sweep("tub rail", "black plastic", at - (0.030, 0, -0.004), [(-0.032, -0.012), (0.032, -0.012), (0.032, 0.002), (0.024, 0.009), (-0.024, 0.009), (-0.032, 0.002)], mirror=True)


def within():
    box("tub floor", "black plastic", (-0.76, FRONT + 0.02, FLOOR - 0.03), (0.76, 4.12, FLOOR), 0.005)
    for y in np.linspace(FRONT + 0.12, 4.05, 14):
        box("tub floor rib", "black plastic", (-0.52, y - 0.028, FLOOR - 0.01), (0.52, y + 0.028, FLOOR + 0.010), 0.006)
    box("tub wall", "black plastic", (0.735, FRONT + 0.02, FLOOR - 0.02), (0.775, 4.12, HIGH - 0.004), 0.01, True)
    box("wheel box", "black plastic", (0.56, AXLES - 0.44, FLOOR - 0.02), (0.76, AXLES + 0.44, FLOOR + 0.16), 0.05, True)
    box("tub front", "paint", (-0.80, FRONT, 0.80), (0.80, FRONT + 0.030, HIGH + 0.006), 0.008)
    box("tub front cover", "black plastic", (-0.78, FRONT + 0.028, FLOOR), (0.78, FRONT + 0.045, HIGH - 0.02), 0.008)
    box("under the tub", "dark", (-0.72, FRONT + 0.05, 0.72), (0.72, 4.05, 0.82), 0.02)


def tailgate(name):
    gate = rounded([(-GATE, 0.838), (GATE, 0.838), (GATE, 1.322), (-GATE, 1.322)], 0.018, 0.02)
    grip = rounded([(-0.215, 1.196), (0.215, 1.196), (0.165, 1.098), (-0.165, 1.098)], 0.022, 0.015)
    panel("tailgate", "paint", tail(), grown(gate, -GAP), HIND, [grip], cell=0.03, deep=0.04)
    panel("grip", "chrome", tail(-0.006), grown(grip, -0.001), HIND, [rounded([(-0.085, 1.136), (0.085, 1.136), (0.072, 1.110), (-0.072, 1.110)], 0.006)], roll=0.005, deep=0.03, sunk=-0.008, cell=0.02)
    panel("behind the grip", "black plastic", tail(-0.045), grown(grip, -0.002), HIND)
    lamp = rounded([(-0.175, 1.274), (0.175, 1.274), (0.170, 1.296), (-0.170, 1.296)], 0.008)
    panel("third brake lamp", "red lamp", tail(), lamp, HIND, roll=0.003, sunk=-0.003)
    xs = np.linspace(-GATE + 0.01, GATE - 0.01, 30)
    sweep("gate rail", "black plastic", tail(-0.022)(np.column_stack([xs, np.full(30, 1.324)])), [(-0.024, -0.008), (0.024, -0.008), (0.022, 0.006), (-0.022, 0.006)])
    box("gate within", "black plastic", (-0.64, 4.105, FLOOR), (0.64, 4.125, 1.315), 0.006)
    if name:
        letters(name)


def letters(name):
    word(name, 0.048, (0.46, float(tail()(np.array([(0.46, 1.185)]))[0, 1]) + 0.004, 1.185), behind=True)


def lamps():
    line = lamp_line()
    facing = (0.5, 0.8, 0)
    inner = float(line[:, 0].max())
    at = lambda points: np.array(points) + (inner, 0)  # noqa: E731
    white = [rounded(at([(-0.084, a), (-0.026, a), (-0.026, b), (-0.084, b), (-0.094, (a + b) / 2)]), 0.010, 0.012) for a, b in ((0.925, 1.030), (1.095, 1.200))]
    glow = rounded(at([(-0.014, 0.897), (-0.105, 0.897), (-0.138, 0.922), (-0.138, 1.034), (-0.096, 1.064), (-0.122, 1.092), (-0.122, 1.196), (-0.092, 1.222), (-0.014, 1.222)]), 0.012, 0.012)
    panel("tail lamp", "dark red lamp", side, grown(line, -0.0015), facing, [grown(glow, 0.0005)], roll=0.005, deep=0.05, sunk=-0.004, cell=0.015, mirror=True)
    panel("tail lamp line", "red lamp", side, glow, facing, white, roll=0.004, deep=0.03, sunk=-0.012, cell=0.012, mirror=True)
    corner = rounded([(4.015, 0.896), (4.085, 0.896), (4.105, 0.912), (4.030, 0.930), (3.992, 0.965), (3.972, 0.945), (3.968, 0.918)], [0.03, 0.006, 0.006, 0.02, 0.006, 0.02, 0.02], 0.012)
    panel("tail lamp corner", "red lamp", side, corner, facing, roll=0.004, deep=0.02, sunk=-0.0075, cell=0.012, mirror=True)
    for z in (0.985, 1.020, 1.055, 1.090, 1.125, 1.160):
        first = float(np.interp(z, [0.958, 1.095, 1.236], [3.985, 4.075, 4.140]))
        last = inner - (0.148 if z < 1.04 else 0.110 if z < 1.08 else 0.132)
        if last - first > 0.02:
            sweep("tail lamp rib", "red lamp", side(np.column_stack([np.linspace(first, last, 10), np.linspace(z - 0.004, z + 0.006, 10)])), [(-0.002, -0.004), (0.002, -0.004), (0.0015, 0.0065), (-0.0015, 0.0065)], (0.55, 0.83, 0), mirror=True)
    for hole in white:
        panel("tail lamp field", "lamp bowl", side, grown(hole, -0.001), facing, roll=0.005, deep=0.01, sunk=0.006, cell=0.012, mirror=True)
        for z in np.linspace(hole[:, 1].min(), hole[:, 1].max(), 5)[1:-1]:
            sweep("tail lamp field rib", "chrome", side(np.column_stack([np.linspace(inner - 0.084, inner - 0.027, 8), np.full(8, z)])), [(-0.0015, -0.004), (0.0015, -0.004), (0.0015, 0.002), (-0.0015, 0.002)], (0.55, 0.83, 0), mirror=True)
        panel("tail lamp cover", "clear", side, grown(hole, -0.001), facing, roll=0.001, deep=0.002, sunk=-0.009, cell=0.02, mirror=True)


def bumper():
    half = np.array([(0.915, 3.985), (0.940, 4.055), (0.940, 4.155), (0.915, 4.235), (0.850, 4.275), (0.700, 4.305), (0.420, 4.322)])
    t = np.linspace(0, 1, 40)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(half, axis=0), axis=1))]) / np.linalg.norm(np.diff(half, axis=0), axis=1).sum()
    path = np.stack([np.interp(t, along, half[:, 0]), np.interp(t, along, half[:, 1]), np.zeros(40)], 1)
    for _ in range(6):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    path[:, 2] = 0.655
    sweep("bumper end", "chrome", path, [(-0.040, -0.102), (-0.022, -0.098), (-0.010, -0.080), (-0.003, -0.040), (0.0, 0.0), (-0.002, 0.055), (-0.010, 0.072), (-0.024, 0.080), (-0.10, 0.080), (-0.10, -0.098)], mirror=True)
    # Above the bright part it is black, high at the corners and low where one steps up.
    high = 0.748 + 0.082 * np.clip((path[:, 0] - 0.600) / 0.130, 0, 1) ** 0.8
    out = np.gradient(path[:, :2], axis=0)
    out = np.column_stack([-out[:, 1], out[:, 0]]) / np.linalg.norm(out, axis=1)[:, None]
    out *= np.sign(out[-1, 1])
    ledge = lambda back, z: np.column_stack([path[:, :2] - out * back, np.broadcast_to(z, 40)])  # noqa: E731
    loft("bumper top", "black plastic", ledge(0.016, 0.728), ledge(0.030, high), 0.004, (0.3, 1, 0))
    loft("bumper top", "black plastic", ledge(0.030, high), ledge(0.050, high + 0.007), 0.004, (0, 0.3, 1))
    loft("bumper top", "black plastic", ledge(0.050, high + 0.007), ledge(0.130, high + 0.007), 0.0, (0, 0, 1))
    box("bumper tread", "black plastic", (-0.45, 4.16, 0.735), (0.45, 4.300, 0.752), 0.008)
    middle = lambda uv: np.stack([uv[:, 0], 4.318 - 0.10 * np.clip((0.300 - np.abs(uv[:, 0])) / 0.05, 0, 1) * np.clip((uv[:, 1] - 0.600) / 0.02, 0, 1) - 0.02 * (uv[:, 0] / 0.42) ** 2, uv[:, 1]], 1)  # noqa: E731
    panel("bumper middle", "black plastic", middle, rounded([(-0.445, 0.556), (0.445, 0.556), (0.430, 0.738), (-0.430, 0.738)], 0.012), HIND, roll=0.005, deep=0.08, cell=0.016)
    box("bumper step", "black rubber", (-0.36, 4.215, 0.592), (0.36, 4.312, 0.606), 0.004)
    box("rear plate", "plate", (-0.186, 4.226, 0.618), (0.186, 4.234, 0.726), 0.003)
    for x in (0.345, -0.345):
        turned("bumper eye", "gloss black", (x, 4.306, 0.650), HIND, [(0, 0.014), (0.004, 0.014), (0.006, 0.010), (0.006, 0)], 24)
    box("behind the bumper", "dark", (-0.86, 4.02, 0.60), (0.86, 4.20, 0.73), 0.02)
    sweep("tow bar", "black plastic", [(-0.50, 4.16, 0.50), (0.50, 4.16, 0.50)], [(-0.035, -0.035), (0.035, -0.035), (0.035, 0.035), (-0.035, 0.035)])
    box("tow tongue", "black plastic", (-0.035, 4.16, 0.455), (0.035, 4.40, 0.485), 0.004)
    turned("tow ball", "chrome", (0, 4.365, 0.485), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)
    for back, way in ((3.545, 1), (3.553, -1)):
        panel("rear flap", "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + 0.10 * (0.5 - uv[:, 1]), uv[:, 1]], 1), rounded([(0.655, 0.24), (0.915, 0.24), (0.905, 0.56), (0.655, 0.60)], 0.02), (0, -way, 0), deep=0.006, mirror=True)


def bar():
    """Bent tube behind the cab, its legs drawn out along the tub."""
    x, z = 0.775, HIGH + 0.012
    hoop = np.array([(x, 2.660, z), (x - 0.005, 2.655, 1.42), (0.70, 2.640, 1.62), (0.655, 2.635, 1.705), (0.565, 2.635, 1.748), (0.0, 2.635, 1.760)])
    whole = np.concatenate([hoop, (hoop * (-1, 1, 1))[-2::-1]])

    def bent(line, many=70, rounds=10):
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
        path = np.stack([np.interp(np.linspace(0, along[-1], many), along, line[:, k]) for k in range(3)], 1)
        for _ in range(rounds):
            path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
        return path

    sweep("bar", "gloss black", bent(whole, 110, 14), ring(0.038, 20), (0, 1, 0))
    leg = np.array([(0.668, 2.640, 1.690), (0.700, 2.78, 1.625), (0.748, 3.02, 1.46), (x, 3.24, 1.345), (x, 3.42, z + 0.022)])
    sweep("bar leg", "gloss black", bent(leg, 40, 6), ring(0.030, 18), (1, 0, 0), mirror=True)
    box("bar foot", "gloss black", (x - 0.040, 2.59, z - 0.006), (x + 0.040, 3.46, z + 0.012), 0.008, True)


def tray(name):
    sides()
    within()
    tailgate(name)
    for build in (lamps, bumper, bar):
        build()
