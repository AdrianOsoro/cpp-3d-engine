"""A mid-sized Japanese sedan of about 2021, the eighth of its line, such as drive as taxis in every Australian town. Built from its outer measures and from
what photographs show, see sedan_8_skin.py; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/sedan_8.py -- FOLDER [colour=0.80,0.80,0.77] [name=WORD] [picture=1]

Makes FOLDER/sedan_8.glb, for scripts/prepare_car.py. y is counted from the front axle, z from the road.
Measures: 2.825 m between the axles, 1.58 and 1.59 m between the wheels, 1.840 m wide, 1.445 m high, 4.885 m long, tyres 215/55 R17."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import inside_cab, moved  # noqa: E402
from lettering import word  # noqa: E402
from panels import box, ring, sweep  # noqa: E402
from sedan_8_body import body  # noqa: E402
from sedan_8_nose import front  # noqa: E402
from sedan_8_skin import AXLES, RIM, TYRE, WIDE  # noqa: E402
from sedan_8_tail import rear  # noqa: E402
from studio import build  # noqa: E402
from wheels import ten_blades  # noqa: E402

TRACKS = (1.580, 1.590)


def parts(name):
    front()
    body()
    rear()
    moved((0, 0.10, -0.345), lambda: inside_cab(mirror=(0, 1.10, 1.660)))
    box("shelf", "trim", (-0.55, 2.62, 0.98), (0.55, 3.30, 1.02), 0.01)
    box("under the floor", "dark", (-0.66, 0.42, 0.195), (0.66, 2.42, 0.300), 0.02)
    box("under the engine", "dark", (-0.55, -0.72, 0.185), (0.55, 0.45, 0.720), 0.03)
    box("under the boot", "dark", (-0.55, 2.40, 0.220), (0.55, 3.40, 0.420), 0.03)
    box("between the rear wheels", "dark", (-0.56, 2.72, 0.400), (0.56, 3.38, 0.760), 0.03)
    sweep("exhaust pipe", "dark metal", [(0.10, 0.50, 0.200), (0.12, 2.30, 0.200), (0.30, 2.70, 0.240), (0.40, 3.30, 0.260)], ring(0.030, 14))
    for y, track in ((0.0, TRACKS[0]), (AXLES, TRACKS[1])):
        sweep("axle", "dark metal", [(-track / 2 + 0.05, y, TYRE), (track / 2 - 0.05, y, TYRE)], ring(0.030, 16))
        for s in (1, -1):
            ten_blades(np.array([s * track / 2, y, TYRE]), s, TYRE, WIDE, RIM)
    if name:
        word(name, 0.030, (0, 3.868, 0.950), True)


build("sedan_8", parts)
