"""A big square Japanese four-wheel drive with four doors and an alloy tray, as farms and mines in Australia drive them. Built from its outer measurements
and from what photographs show; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/ute_70.py -- FOLDER [colour=0.80,0.80,0.77] [name=WORD] [picture=1]

Makes FOLDER/ute_70.glb, for scripts/prepare_car.py. y is counted from the front axle, z from the road.
As sold in Australia. Measures: 3.18 m between the axles, 1.555 and 1.46 m between the wheels, 1.945 m high, tyres 265/70 R16."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import below, inside_cab, window  # noqa: E402
from panels import box, grown, panel, ring, rounded, sweep, turned  # noqa: E402
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, doors, front_arches, top, windscreen  # noqa: E402
from s70_nose import nose  # noqa: E402
from s70_outside import antenna, rod_mirrors, snorkel, steps, wheels  # noqa: E402
from s70_skin import CREASES, GAP, LEFT, half_wide, side  # noqa: E402
from studio import build  # noqa: E402

AXLES, CAB_BACK = 3.18, 2.77


def rear_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    r = 0.07
    turn = np.clip((u - (CAB_BACK - r)) / r, 0, np.pi / 2)
    beyond = np.maximum(u - (CAB_BACK - r) - r * np.pi / 2, 0)
    y = np.where(turn > 0, CAB_BACK - r + r * np.sin(turn), u)
    return np.stack([half_wide(z) - r * (1 - np.cos(turn)) - beyond, y, z], 1)


def back_wall(uv):  # (x, z)
    ribs = 0.006 * np.exp(-(((uv[:, 1] - 1.08) / 0.03) ** 2)) + 0.006 * np.exp(-(((uv[:, 1] - 0.95) / 0.03) ** 2))
    return np.stack([uv[:, 0], CAB_BACK + 0.001 + ribs, uv[:, 1]], 1)


def cab():
    """What closes it behind the doors, and the dark behind all gaps."""
    line = rounded([(2.165, 0.475), (2.60, 0.475), (2.80, 0.62), (2.80, 1.84), (2.62, 1.84), (2.62, 1.02), (2.505, 0.925), (2.335, 0.735)], [0.025, 0.05, 0.02, 0.012, 0.012, 0.05, 0.12, 0.25])
    panel("rear corner", "paint", rear_corner, grown(line, -GAP), LEFT, cell=0.025, creases=CREASES, mirror=True)
    hole = rounded([(-0.56, 1.33), (0.56, 1.33), (0.50, 1.74), (-0.50, 1.74)], 0.06)
    panel("back wall", "paint", back_wall, rounded([(-0.765, 0.62), (0.765, 0.62), (0.755, 1.28), (0.645, 1.855), (-0.645, 1.855), (-0.755, 1.28)], 0.02), (0, 1, 0), [hole])
    window("back window", back_wall, hole, (0, 1, 0), clear="dark glass")
    # Dark behind all gaps, so that nobody sees through them.
    holes = [rounded([(0.95, 1.285), (1.71, 1.285), (1.71, 1.775), (1.33, 1.775)], 0.03), rounded([(1.78, 1.285), (2.57, 1.285), (2.55, 1.775), (1.78, 1.775)], 0.03)]
    shell = rounded([(0.56, 0.485), (2.18, 0.485), (2.38, 0.72), (2.72, 0.80), (2.72, 1.82), (1.22, 1.82), (0.72, 1.27), (0.56, 1.20)], 0.03)
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.020, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.024, mirror=True)


def tray():
    """An alloy tray with sides that fold down, and the rack behind the cab."""
    front, back, wide, floor, high = 2.86, 4.72, 0.915, 0.955, 1.225
    box("tray floor", "alloy", (-wide + 0.01, front, floor - 0.045), (wide - 0.01, back, floor), 0.006)
    for y in np.linspace(front + 0.15, back - 0.12, 6):
        box("tray bearer", "alloy", (-0.86, y - 0.02, floor - 0.105), (0.86, y + 0.02, floor - 0.045), 0.004)

    def board(name, low, high_, along, mirror=False):  # one side: three pressed channels, a rail above and below
        steps = 3
        tall = (high_[2] - low[2]) / steps
        out = 0 if along == 1 else 1
        for k in range(steps):
            a, b = np.array(low, float), np.array(high_, float)
            a[2], b[2] = low[2] + k * tall + 0.0015, low[2] + (k + 1) * tall - 0.0015
            box(name, "alloy", a, b, 0.007, mirror)
            a[out], b[out] = high_[out] - 0.004, high_[out] + 0.006
            a[2], b[2] = a[2] + 0.018, a[2] + 0.030
            a[along] += 0.01
            b[along] -= 0.01
            box(name + " rib", "alloy", a, b, 0.003, mirror)

    board("side board", (wide - 0.028, front + 0.05, floor - 0.02), (wide, back - 0.035, high), 1, True)
    board("tail board", (-wide + 0.03, back - 0.028, floor - 0.02), (wide - 0.03, back, high), 0)
    for y in (front + 0.022, (front + back) / 2, back - 0.018):
        box("tray post", "alloy", (wide - 0.036, y - 0.022, floor - 0.05), (wide + 0.008, y + 0.022, high + 0.006), 0.005, True)
    for y in (front + 0.09, (front + back) / 2 + 0.07, back - 0.09):
        box("latch", "chrome", (wide + 0.002, y - 0.012, high - 0.085), (wide + 0.018, y + 0.012, high - 0.005), 0.004, True)
    for y in np.linspace(front + 0.3, back - 0.3, 3):
        box("hinge", "alloy", (wide - 0.01, y - 0.03, floor - 0.040), (wide + 0.012, y + 0.03, floor + 0.005), 0.005, True)
    # Rack: two uprights bent in at the top, a mesh for the window.
    lines = np.array([(0.80, front + 0.03, floor), (0.80, front + 0.03, 1.55), (0.755, front + 0.03, 1.90), (0.66, front + 0.03, 1.985), (0.0, front + 0.03, 1.985)])
    whole = rounded(np.concatenate([lines[:-1, ::2], lines[-2::-1, ::2] * (-1, 1)]), [0, 0.2, 0.09, 0.05, 0.05, 0.09, 0.2, 0], 0.03)
    cut = int(np.argmin(np.linalg.norm(whole - (0.80, floor), axis=1)))
    whole = np.roll(whole, -cut, 0)
    whole = np.array([p for p in whole if p[1] > floor + 1e-6])
    sweep("rack", "alloy", np.stack([whole[:, 0], np.full(len(whole), front + 0.03), whole[:, 1]], 1), [(-0.022, -0.020), (0.022, -0.020), (0.022, 0.020), (-0.022, 0.020)], (0, 1, 0))
    box("rack bar", "alloy", (-0.79, front + 0.012, 1.285), (0.79, front + 0.048, 1.325), 0.005)
    for x in (-0.52, -0.26, 0.0, 0.26, 0.52):
        box("rack rod", "alloy", (x - 0.010, front + 0.02, 1.32), (x + 0.010, front + 0.04, 1.97), 0.004)
    panel("head board", "alloy", lambda uv: np.stack([uv[:, 0], front + 0.036 + 0.004 * np.cos(uv[:, 1] * 2 * np.pi / 0.08), uv[:, 1]], 1), rounded([(-0.78, floor), (0.78, floor), (0.78, 1.29), (-0.78, 1.29)], 0.004), (0, 1, 0), cell=0.02)
    # Guards over the rear wheels, flaps, lamps and plate.
    t = np.radians(np.linspace(8, 172, 28))
    path = np.stack([np.full(28, REAR_TRACK / 2 + 0.01), AXLES + 0.455 * np.cos(t), TYRE + 0.42 * np.sin(t)], 1)
    sweep("rear guard", "black plastic", path, [(-0.16, -0.006), (0.16, -0.006), (0.16, -0.030), (0.166, -0.030), (0.166, 0.004), (-0.16, 0.004)], np.stack([np.zeros(28), np.cos(t), np.sin(t)], 1), mirror=True)
    box("rear flap", "black rubber", (0.60, AXLES + 0.47, 0.24), (0.875, AXLES + 0.482, 0.66), 0.004, True)
    box("lamp board", "black plastic", (-0.90, back - 0.075, floor - 0.165), (0.90, back - 0.035, floor - 0.048), 0.008)
    for a, b, stuff in ((0.60, 0.70, "white lamp"), (0.70, 0.79, "amber"), (0.79, 0.885, "red lamp")):
        box("rear lamp", stuff, (a + 0.001, back - 0.045, floor - 0.150), (b - 0.001, back - 0.018, floor - 0.065), 0.006, True)
    box("rear plate", "plate", (-0.186, back - 0.036, floor - 0.172), (0.186, back - 0.028, floor - 0.048), 0.003)
    sweep("tow bar", "black plastic", [(-0.55, back - 0.12, 0.60), (0.55, back - 0.12, 0.60)], [(-0.035, -0.035), (0.035, -0.035), (0.035, 0.035), (-0.035, 0.035)])
    box("tow tongue", "black plastic", (-0.035, back - 0.14, 0.555), (0.035, back + 0.07, 0.585), 0.004)
    turned("tow ball", "chrome", (0, back + 0.035, 0.585), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)


def parts(name):
    doors()
    nose(name)
    windscreen()
    top(2.785)
    cab()
    inside_cab()
    front_arches()
    steps(2.50)
    snorkel()
    antenna()
    rod_mirrors()
    tray()
    below(AXLES, 4.62, (2.45, 3.6, 4.5), (FRONT_TRACK, REAR_TRACK), TYRE)
    box("fuel tank", "dark", (-0.36, 3.45, 0.55), (0.36, 4.25, 0.80), 0.05)
    box("exhaust box", "dark metal", (-0.62, 1.95, 0.50), (-0.45, 2.55, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.53, 2.5, 0.56), (-0.53, 2.75, 0.62), (-0.55, 3.3, 0.86), (-0.60, 3.75, 0.70), (-0.80, 3.95, 0.60)], ring(0.027, 14))
    wheels(AXLES)


build("ute_70", parts)
