"""A round-shouldered Japanese ute with two rows of seats and a tub: the ninth of its line, sold in Australia since the end of 2025. Built from its outer measures and from
what photographs show, see ute_9_skin.py; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/ute_9.py -- FOLDER [colour=0.80,0.80,0.77] [signs=FOLDER] [picture=1]

Makes FOLDER/ute_9.glb, for scripts/prepare_car.py. y is counted from the front axle, z from the road.
Measures: 3.085 m between the axles, 1.535 and 1.55 m between the wheels, 1.855 m wide, 1.815 m high, 5.320 m long, tyres 265/60 R18."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import below, inside_cab, moved  # noqa: E402
from panels import box, sweep, ring  # noqa: E402
from studio import build  # noqa: E402
from ute_8_body import body  # noqa: E402
from ute_9_nose import front  # noqa: E402
from ute_8_skin import AXLES, TYRE, WIDE  # noqa: E402
from ute_9_side import outside  # noqa: E402
from ute_9_tray import tray  # noqa: E402
from ute_9_wheel import twin_spokes  # noqa: E402

TRACKS = (1.535, 1.550)
RIM = 0.2535  # as far out as metal shows: 0.66 of the tyre's radius


def parts():
    front()
    body(outside)
    tray()
    moved((0, -0.24, -0.075), inside_cab)
    below(AXLES, 4.10, (2.2, 3.4, 4.0), TRACKS, TYRE)
    box("fuel tank", "dark", (0.20, 1.60, 0.42), (0.62, 2.75, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.35, 1.2, 0.50), (-0.38, 2.4, 0.52), (-0.52, 2.8, 0.70), (-0.56, 3.3, 0.72), (-0.70, 3.75, 0.52)], ring(0.030, 14))
    for y, track in ((0.0, TRACKS[0]), (AXLES, TRACKS[1])):
        for s in (1, -1):
            twin_spokes(np.array([s * track / 2, y, TYRE]), s, TYRE, WIDE, RIM)


build("ute_9", parts)
