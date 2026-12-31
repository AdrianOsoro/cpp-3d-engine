"""A square-nosed ute with two rows of seats and a tub, the one that Australians now buy most. Built from its outer measures and from what photographs
show, see ute_6_skin.py; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/ute_6.py -- FOLDER [colour=0.80,0.80,0.77] [name=WORD] [picture=1]

Makes FOLDER/ute_6.glb, for scripts/prepare_car.py. y is counted from the front axle, z from the road.
Measures: 3.270 m between the axles, 1.620 m between the wheels, 1.918 m wide with its arches, 5.370 m long, tyres 255/70 R17."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import below, inside_cab, moved  # noqa: E402
from panels import box, ring, sweep  # noqa: E402
from studio import build  # noqa: E402
from ute_6_body import body  # noqa: E402
from ute_6_nose import front  # noqa: E402
from ute_6_skin import AXLES, RIM, TYRE, WIDE  # noqa: E402
from ute_6_tray import tray  # noqa: E402
from wheels import six_broad_spokes  # noqa: E402

TRACKS = (1.620, 1.620)


def parts(name):
    front()
    body()
    tray(name)
    moved((0, 0.0, -0.055), inside_cab)
    below(AXLES, 4.30, (2.3, 3.6, 4.2), TRACKS, TYRE)
    box("engine room", "dark", (-0.56, -0.60, 0.68), (0.56, 0.64, 1.04), 0.03)
    box("over the rear axle", "dark", (-0.60, AXLES - 0.50, 0.66), (0.60, AXLES + 0.50, 0.84), 0.03)
    box("fuel tank", "dark", (0.20, 1.75, 0.42), (0.62, 2.90, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.35, 1.3, 0.50), (-0.38, 2.6, 0.52), (-0.52, 3.0, 0.70), (-0.56, 3.5, 0.72), (-0.66, 4.05, 0.50), (-0.72, 4.18, 0.47)], ring(0.030, 14))
    for y, track in ((0.0, TRACKS[0]), (AXLES, TRACKS[1])):
        for s in (1, -1):
            six_broad_spokes(np.array([s * track / 2, y, TYRE]), s, TYRE, WIDE, RIM)


build("ute_6", parts)
