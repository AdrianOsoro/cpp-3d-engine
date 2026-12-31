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
from panels import box, grown, panel, ring, rounded, sweep  # noqa: E402
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, doors, front_arches, top, windscreen  # noqa: E402
from s70_nose import nose  # noqa: E402
from s70_outside import antenna, rod_mirrors, snorkel, steps, wheels  # noqa: E402
from s70_skin import CREASES, GAP, LEFT, half_wide, side  # noqa: E402
from studio import build  # noqa: E402
from ute_70_tray import tray  # noqa: E402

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
    line = rounded([(2.165, 0.475), (2.60, 0.475), (2.80, 0.62), (2.80, 1.80), (2.62, 1.80), (2.62, 1.02), (2.505, 0.925), (2.335, 0.735)], [0.025, 0.05, 0.02, 0.012, 0.012, 0.05, 0.12, 0.25])
    panel("rear corner", "paint", rear_corner, grown(line, -GAP), LEFT, cell=0.025, creases=CREASES, mirror=True)
    hole = rounded([(-0.56, 1.29), (0.56, 1.29), (0.50, 1.70), (-0.50, 1.70)], 0.06)
    panel("back wall", "paint", back_wall, rounded([(-0.765, 0.62), (0.765, 0.62), (0.755, 1.25), (0.645, 1.815), (-0.645, 1.815), (-0.755, 1.25)], 0.02), (0, 1, 0), [hole])
    window("back window", back_wall, hole, (0, 1, 0), clear="dark glass")
    # Dark behind all gaps, so that nobody sees through them.
    holes = [rounded([(0.90, 1.250), (1.68, 1.250), (1.725, 1.752), (1.27, 1.752)], 0.03), rounded([(1.81, 1.250), (2.59, 1.250), (2.535, 1.752), (1.835, 1.752)], 0.03)]
    shell = rounded([(0.56, 0.485), (2.18, 0.485), (2.38, 0.72), (2.72, 0.80), (2.72, 1.785), (1.19, 1.785), (0.75, 1.25), (0.56, 1.20)], 0.03)
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.020, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.024, mirror=True)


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
    tray(AXLES)
    below(AXLES, 4.62, (2.45, 3.6, 4.5), (FRONT_TRACK, REAR_TRACK), TYRE)
    box("fuel tank", "dark", (-0.36, 3.45, 0.55), (0.36, 4.25, 0.80), 0.05)
    box("exhaust box", "dark metal", (-0.62, 1.95, 0.50), (-0.45, 2.55, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.53, 2.5, 0.56), (-0.53, 2.75, 0.62), (-0.55, 3.3, 0.86), (-0.60, 3.75, 0.70), (-0.80, 3.95, 0.60)], ring(0.027, 14))
    wheels(AXLES)


build("ute_70", parts)
