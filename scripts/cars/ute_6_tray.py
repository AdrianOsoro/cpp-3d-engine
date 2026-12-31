"""The square-nosed ute's tub: its sides, tailgate, lamps and bumper."""
import numpy as np

from cab import LEFT, wheel_house
from lettering import word
from panels import box, circle, grown, loft, panel, rounded, smooth, sweep, turned
from s70_skin import table
from tub import inner_tub, tow_ball
from ute_6_nose import arch
from ute_6_skin import AXLES, GAP, side, tail, u_behind

HIND = (0, 1, 0)
FRONT, FLOOR, HIGH, GATE = 2.770, 0.870, 1.352, 0.703  # the tub's fore end within, floor and edge; half the tailgate
FORE = [(2.714, HIGH), (2.712, 1.331), (2.700, 1.182), (2.682, 0.965), (2.657, 0.718), (2.640, 0.462)]  # the fore edge of its sides
ARCH = [(2.783, 0.455), (2.799, 0.666), (2.846, 0.791), (2.936, 0.900), (3.077, 0.966), (3.221, 0.985), (3.367, 0.972), (3.518, 0.908), (3.647, 0.786), (3.726, 0.655), (3.760, 0.480)]
FLARE = [(2.698, 0.455), (2.708, 0.560), (2.738, 0.720), (2.827, 0.896), (2.938, 0.984), (3.079, 1.036), (3.223, 1.053), (3.392, 1.038), (3.546, 0.968), (3.671, 0.848), (3.752, 0.722), (3.795, 0.600), (3.812, 0.480)]
IN, OUT = smooth(ARCH), smooth(FLARE)
LOW = table([(3.70, 0.758), (3.97, 0.768), (4.60, 0.786)], 0.03)  # the painted side's lower edge behind the wheel
INNER = float(u_behind(GATE)) - 0.002


def lamp_line():  # (u, z)
    return rounded([(4.226, 0.927), (4.292, 0.904), (INNER, 0.901), (INNER, 1.271), (4.248, 1.273), (4.188, 1.250), (4.176, 1.150), (4.184, 0.965)], [0.05, 0.05, 0.010, 0.010, 0.04, 0.03, 0.3, 0.03], 0.015)


def sides():
    lamp = grown(lamp_line(), 0.0022)
    seam = lamp[lamp[:, 0] < INNER - 0.004]  # the lamp's outline without its inner edge, from below round the front to above
    k = int(np.argmax(np.linalg.norm(seam - np.roll(seam, 1, 0), axis=1)))
    seam = np.roll(seam, -k, 0)
    if seam[0, 1] > seam[-1, 1]:
        seam = seam[::-1]
    out = [p for p in OUT if p[1] > LOW(p[0]) or p[0] < AXLES]
    inner = INNER + 0.002
    line = [*FORE[::-1], (inner, HIGH), (inner, 1.2735), *seam[::-1], (inner, 0.8985), (inner, float(LOW(4.4))), (4.10, float(LOW(4.1))), (out[-1][0] + 0.004, float(LOW(3.75))), *out[::-1]]
    radii = [0.02, 0.4, 0.4, 0.4, 0.2, 0.01, 0.012, 0.004, *[0.0] * len(seam), 0.004, 0.015, 0.3, 0.01, *[0.0] * (len(out) - 1), 0.01]
    panel("tub side", "paint", side, grown(rounded(line, radii, 0.02), -GAP), LEFT, cell=0.020, deep=0.03, mirror=True)
    arch(side, IN, OUT)
    wheel_house(side, IN, (AXLES, 0.42))
    flap = rounded([(2.868, 1.080), (2.892, 1.052), (2.995, 1.054), (3.090, 1.090), (3.097, 1.168), (3.066, 1.201), (2.892, 1.196), (2.868, 1.168)], 0.02)
    panel("fuel flap", "paint", side, flap, LEFT, roll=0.004, deep=0.004, sunk=-0.0022)
    # Black below the paint, with a step let into it ahead of the bumper.
    hollow = rounded([(3.960, 0.555), (4.230, 0.580), (4.230, 0.700), (3.930, 0.690)], 0.03)
    low = rounded([(3.813, 0.480), (3.840, 0.470), (4.300, 0.530), (4.420, 0.560), (4.420, float(LOW(4.4))), (4.10, float(LOW(4.1))), (3.740, float(LOW(3.74))), (3.754, 0.722), (3.797, 0.600)], [0.01, 0.02, 0.05, 0.02, 0.01, 0.3, 0.004, 0.05, 0.05], 0.02)
    panel("under the paint", "black plastic", side, grown(low, -GAP), LEFT, [hollow], cell=0.02, deep=0.05, sunk=0.004, mirror=True)
    panel("step's hollow", "dark", side, grown(hollow, 0.01), LEFT, sunk=0.11, cell=0.04, mirror=True)
    box("corner step", "black plastic", (0.74, 3.96, 0.545), (0.868, 4.24, 0.572), 0.006, True)
    us = np.linspace(FORE[0][0] + 0.01, INNER - 0.005, 90)
    at = side(np.column_stack([us, np.full(90, HIGH - 0.004)]))
    sweep("tub rail", "black plastic", at - (0.030, 0, -0.004), [(-0.032, -0.012), (0.032, -0.012), (0.032, 0.002), (0.024, 0.009), (-0.024, 0.009), (-0.032, 0.002)], mirror=True)


def pressed(back=0.0):
    """The tailgate's skin: below a line across it, whose ends run down to the corners, it stands back."""
    flat = tail(back)

    def skin(uv):
        x, z = np.abs(uv[:, 0]), uv[:, 1]
        line = np.interp(x, [0.0, 0.485, 0.500, 0.640, 0.70], [1.020, 1.020, 1.010, 0.895, 0.840])
        t = np.clip((line - z) / 0.030 + 0.5, 0, 1)
        lip = np.clip((z - 1.262) / 0.05, 0, 1)
        return flat(uv) - np.stack([np.zeros(len(uv)), 0.013 * t * t * (3 - 2 * t) - 0.012 * lip * lip * (3 - 2 * lip), np.zeros(len(uv))], 1)
    return skin


def tailgate(name):
    gate = rounded([(-GATE, 0.792), (GATE, 0.792), (GATE, 1.362), (-GATE, 1.362)], 0.014, 0.02)
    grip = rounded([(-0.186, 1.366), (0.186, 1.366), (0.186, 1.290), (0.155, 1.247), (-0.155, 1.247), (-0.186, 1.290)], [0.003, 0.003, 0.02, 0.015, 0.015, 0.02], 0.015)
    cut = rounded([(GATE, 0.792), (GATE, 1.362), (0.188, 1.362), (0.188, 1.290), (0.156, 1.245), (-0.156, 1.245), (-0.188, 1.290), (-0.188, 1.362), (-GATE, 1.362), (-GATE, 0.792)], [0.014, 0.014, 0.003, 0.02, 0.015, 0.015, 0.02, 0.003, 0.014, 0.014], 0.02)
    panel("tailgate", "paint", pressed(), grown(cut, -GAP), HIND, cell=0.012, deep=0.04)
    hand = rounded([(-0.105, 1.314), (0.105, 1.314), (0.105, 1.285), (0.080, 1.262), (-0.080, 1.262), (-0.105, 1.285)], 0.010)
    panel("grip", "black plastic", tail(), grown(grip, -0.001), HIND, [hand], roll=0.004, deep=0.03, sunk=-0.006, cell=0.02)
    panel("behind the grip", "dark", tail(-0.040), grown(hand, 0.01), HIND)
    box("grip's bar", "gloss black", (-0.100, 4.352, 1.292), (0.100, 4.378, 1.314), 0.005)
    xs = np.linspace(-GATE + 0.01, GATE - 0.01, 30)
    sweep("gate rail", "black plastic", tail(-0.022)(np.column_stack([xs, np.full(30, 1.364)])), [(-0.030, -0.006), (0.030, -0.006), (0.028, 0.008), (-0.028, 0.008)])
    box("gate within", "black plastic", (-0.69, 4.300, FLOOR), (0.69, 4.322, 1.355), 0.006)
    # A plain badge.
    oval = circle((0, 1.138), 1, 72)
    oval = (oval - (0, 1.138)) * (0.122, 0.054) + (0, 1.138)
    panel("rear badge", "gloss black", tail(), oval, HIND, roll=0.006, deep=0.012, sunk=-0.010, cell=0.02)
    sweep("rear badge ring", "chrome", tail(0.012)((oval - (0, 1.138)) * 0.90 + (0, 1.138)), [(-0.006, -0.004), (0.006, -0.004), (0.004, 0.004), (-0.004, 0.004)], HIND, closed=True)
    if name:
        word(name, 0.048, (0.40, float(pressed()(np.array([(0.40, 0.940)]))[0, 1]) + 0.004, 0.940), behind=True)


def lamps():
    line, facing = lamp_line(), (0.5, 0.8, 0)
    at = lambda points: np.array(points) + (INNER, 0)  # noqa: E731
    white = [rounded(at([(-0.026, 1.098), (-0.026, 1.218), (-0.092, 1.218), (-0.092, 1.160), (-0.060, 1.125), (-0.060, 1.098)]), 0.008, 0.012),
             rounded(at([(-0.026, 0.958), (-0.026, 1.080), (-0.060, 1.080), (-0.072, 1.045), (-0.096, 1.015), (-0.100, 0.958)]), 0.008, 0.012)]
    glow = rounded(at([(-0.015, 0.922), (-0.122, 0.922), (-0.128, 1.030), (-0.086, 1.075), (-0.086, 1.108), (-0.128, 1.166), (-0.248, 1.166), (-0.246, 1.225), (-0.215, 1.244), (-0.015, 1.248)]), [0.006, 0.02, 0.02, 0.02, 0.02, 0.02, 0.012, 0.02, 0.02, 0.006], 0.012)
    low = rounded(at([(-0.248, 0.985), (-0.250, 1.034), (-0.160, 1.034), (-0.142, 0.932), (-0.195, 0.940)]), 0.010, 0.012)
    panel("tail lamp", "dark red lamp", side, grown(line, -0.0015), facing, [grown(glow, 0.0005), grown(low, 0.0005)], roll=0.005, deep=0.05, sunk=-0.004, cell=0.014, mirror=True)
    panel("tail lamp light", "red lamp", side, glow, facing, white, roll=0.004, deep=0.03, sunk=-0.009, cell=0.012, mirror=True)
    panel("tail lamp corner", "red lamp", side, low, facing, roll=0.004, deep=0.03, sunk=-0.007, cell=0.012, mirror=True)
    for z in (1.185, 1.205, 1.225):
        sweep("tail lamp rib", "dark red lamp", side(np.column_stack([INNER + np.linspace(-0.245, -0.155, 8), np.full(8, z)])) + (0.004, 0.004, 0), [(-0.002, -0.0025), (0.002, -0.0025), (0.002, 0.0025), (-0.002, 0.0025)], (0.55, 0.83, 0), mirror=True)
    for hole in white:
        panel("tail lamp field", "white lamp", side, grown(hole, -0.001), facing, roll=0.005, deep=0.01, sunk=0.006, cell=0.012, mirror=True)
        panel("tail lamp cover", "clear", side, grown(hole, -0.001), facing, roll=0.001, deep=0.002, sunk=-0.007, cell=0.02, mirror=True)


def bumper():
    half = np.array([(0.872, 4.215), (0.895, 4.270), (0.895, 4.345), (0.872, 4.415), (0.805, 4.460), (0.640, 4.490), (0.375, 4.500)])
    t = np.linspace(0, 1, 40)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(half, axis=0), axis=1))]) / np.linalg.norm(np.diff(half, axis=0), axis=1).sum()
    path = np.stack([np.interp(t, along, half[:, 0]), np.interp(t, along, half[:, 1]), np.full(40, 0.655)], 1)
    for _ in range(5):
        path[1:-1, :2] = (path[:-2, :2] + 2 * path[1:-1, :2] + path[2:, :2]) / 4
    sweep("bumper end", "slate", path, [(-0.045, -0.078), (-0.020, -0.074), (-0.006, -0.055), (0.0, 0.0), (-0.004, 0.044), (-0.014, 0.058), (-0.030, 0.062), (-0.10, 0.062), (-0.10, -0.078)], mirror=True)
    out = np.gradient(path[:, :2], axis=0)
    out = np.column_stack([-out[:, 1], out[:, 0]]) / np.linalg.norm(out, axis=1)[:, None]
    out *= np.sign(out[-1, 1])
    ledge = lambda back, z: np.column_stack([path[:, :2] - out * back, np.full(40, z)])  # noqa: E731
    loft("bumper top", "black plastic", ledge(0.022, 0.716), ledge(0.034, 0.734), 0.003, (0.3, 1, 0.4))
    loft("bumper top", "black plastic", ledge(0.034, 0.734), ledge(0.150, 0.736), 0.0, (0, 0, 1))
    middle = lambda uv: np.stack([uv[:, 0], 4.492 - 0.105 * np.clip((0.335 - np.abs(uv[:, 0])) / 0.05, 0, 1) * np.clip((uv[:, 1] - 0.606) / 0.02, 0, 1), uv[:, 1]], 1)  # noqa: E731
    panel("bumper middle", "black plastic", middle, rounded([(-0.385, 0.565), (0.385, 0.565), (0.385, 0.735), (0.300, 0.780), (-0.300, 0.780), (-0.385, 0.735)], 0.012), HIND, roll=0.005, deep=0.08, cell=0.014)
    box("bumper step", "black rubber", (-0.31, 4.405, 0.600), (0.31, 4.488, 0.613), 0.004)
    box("rear plate", "plate", (-0.186, 4.392, 0.628), (0.186, 4.400, 0.738), 0.003)
    for x in (0.77, 0.50, -0.50, -0.77):
        y = float(np.interp(abs(x), path[::-1, 0], path[::-1, 1])) + 0.001
        turned("bumper eye", "gloss black", (x, y, 0.665), (np.sign(x) * (0.35 if abs(x) > 0.7 else 0.1), 1, 0), [(-0.005, 0.014), (0.003, 0.014), (0.005, 0.010), (0.005, 0)], 24)
    box("behind the bumper", "dark", (-0.80, 4.20, 0.60), (0.80, 4.385, 0.775), 0.02)
    tow_ball(4.33, 0.50)
    for back, way in ((3.800, 1), (3.808, -1)):
        panel("rear flap", "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + 0.10 * (0.5 - uv[:, 1]), uv[:, 1]], 1), rounded([(0.655, 0.24), (0.930, 0.24), (0.920, 0.50), (0.655, 0.54)], 0.02), (0, -way, 0), deep=0.006, mirror=True)


def tray(name):
    sides()
    inner_tub(FRONT, 4.31, FLOOR, HIGH, AXLES)
    tailgate(name)
    lamps()
    bumper()
