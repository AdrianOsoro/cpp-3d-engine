"""The wagon of the 70 series: the nose, windscreen and doors of ute_70.py, and behind them a closed body with two back doors, the narrow one on the car's
left. Built from its outer measurements and from what photographs show; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/wagon_70.py -- FOLDER [colour=0.80,0.80,0.77] [name=WORD] [picture=1]

Makes FOLDER/wagon_70.glb, for scripts/prepare_car.py. As sold in Australia. Measures: 4.91 m long without the spare wheel, 1.87 m wide, 1.94 m high, 2.73 m between the axles."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import below, inside_cab, window  # noqa: E402
from panels import box, grown, panel, ring, rounded, sweep  # noqa: E402
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, doors, flare, front_arches, top, windscreen  # noqa: E402
from s70_nose import nose  # noqa: E402
from s70_outside import antenna, broad_mirrors, snorkel, steps, wheels  # noqa: E402
from s70_skin import CREASES, GAP, LEFT  # noqa: E402
from studio import build  # noqa: E402
from wagon_70_back import BACK, ROUND, SPLIT, back, back_doors, bumper, lamps, quarter, spare_wheel  # noqa: E402

AXLES = 2.73  # y of the rear axle
REAR_ARCH = [(AXLES + 0.487, 0.55), (AXLES + 0.475, 0.735), (AXLES + 0.340, 0.973), (AXLES - 0.310, 0.970), (AXLES - 0.420, 0.840), (AXLES - 0.520, 0.680), (AXLES - 0.630, 0.475)]
HIND = [*REAR_ARCH[:2:-1], (2.632, 0.972), (2.632, 1.829)]  # the rear door: the rubber over the wheel lies on its corner


def body():
    end = BACK - ROUND + ROUND * np.pi / 2 - 0.012
    line = rounded([(2.632, 0.972), *REAR_ARCH[2::-1], (end, 0.55), (end, 1.84), (2.632, 1.84)], [0.006, 0.12, 0.08, 0.01, 0.012, 0.012, 0.012])
    hole = rounded([(2.735, 1.305), (3.665, 1.305), (3.665, 1.765), (2.735, 1.765)], [0.04, 0.05, 0.06, 0.04])
    vent = rounded([(3.118, 1.086), (3.385, 1.086), (3.385, 1.172), (3.118, 1.172)], 0.014)
    panel("quarter", "paint", quarter, grown(line, -GAP), LEFT, [hole, vent], cell=0.025, creases=CREASES, mirror=True)
    end_of_glass = end - 0.004
    panel("quarter glass edge", "gloss black", quarter, rounded([(2.672, 1.283), (end_of_glass, 1.283), (end_of_glass, 1.812), (2.672, 1.812)], [0.03, 0.006, 0.006, 0.03]), LEFT, [grown(hole, -0.004)], roll=0.0015, deep=0.004, sunk=-0.0025, cell=0.025, mirror=True)
    window("quarter window", quarter, hole, LEFT, True, "dark glass", frame=0.022)
    panel("vent", "black plastic", quarter, grown(vent, -0.002), LEFT, roll=0.003, sunk=0.006, mirror=True)
    for z in (1.107, 1.129, 1.151):
        sweep("vent bar", "black plastic", quarter(np.stack([np.linspace(3.20, 3.375, 6), np.full(6, z)], 1)), [(-0.004, -0.006), (0.004, -0.006), (0.004, 0.006), (-0.004, 0.006)], LEFT, mirror=True)
    lid = rounded([(3.150, 0.886), (3.332, 0.886), (3.332, 1.048), (3.150, 1.048)], 0.022)  # the fuel's, on the right
    right = lambda uv: quarter(uv) * (-1, 1, 1)  # noqa: E731
    panel("fuel lid rim", "dark", right, grown(lid, 0.003), (-1, 0, 0), roll=0.0005, sunk=-0.0006)
    panel("fuel lid", "paint", right, lid, (-1, 0, 0), roll=0.002, sunk=-0.0022)


def lining():
    """Dark behind all gaps, and what one sees through the windows."""
    holes = [rounded([(0.95, 1.285), (1.71, 1.285), (1.71, 1.775), (1.33, 1.775)], 0.03), rounded([(1.78, 1.285), (2.57, 1.285), (2.57, 1.775), (1.78, 1.775)], 0.03), rounded([(2.70, 1.285), (3.69, 1.285), (3.69, 1.785), (2.70, 1.785)], 0.03)]
    shell = rounded([(0.56, 0.485), (2.13, 0.485), (2.30, 0.76), (2.50, 0.95), (3.02, 0.95), (3.20, 0.76), (3.28, 0.60), (3.72, 0.60), (3.72, 1.82), (1.22, 1.82), (0.72, 1.27), (0.56, 1.20)], 0.03)
    panel("liner", "dark", quarter, shell, LEFT, holes, sunk=0.020, mirror=True)
    panel("liner within", "trim", quarter, shell, (-1, 0, 0), holes, sunk=-0.024, mirror=True)
    whole = [(-0.70, 0.60), (0.70, 0.60), (0.70, 1.27), (0.60, 1.81), (-0.60, 1.81), (-0.70, 1.27)]
    holes = [rounded([(SPLIT + s * 0.04, 1.30), (s * 0.65, 1.30), (s * 0.565, 1.77), (SPLIT + s * 0.04, 1.77)], 0.02) for s in (1, -1)]
    panel("back liner", "dark", back, rounded(whole, 0.03), (0, 1, 0), holes, sunk=0.022)
    panel("back liner within", "trim", back, rounded(whole, 0.03), (0, -1, 0), holes, sunk=-0.028)
    box("load floor", "trim", (-0.72, 2.50, 0.80), (0.72, BACK - 0.04, 0.84), 0.01)
    box("wheel house rear", "dark", (0.42, AXLES - 0.42, 0.955), (0.79, AXLES + 0.42, 0.985), 0.01, True)
    box("wheel house rear within", "dark", (0.40, AXLES - 0.48, 0.50), (0.45, AXLES + 0.48, 0.97), 0.01, True)


def parts(name):
    doors(HIND)
    nose(name)
    windscreen()
    top(BACK - 0.075)
    body()
    back_doors()
    spare_wheel()
    lamps()
    bumper()
    lining()
    inside_cab()
    front_arches()
    steps(2.187)
    snorkel()
    antenna()
    broad_mirrors()
    flare(REAR_ARCH, (AXLES, 0.45))
    box("rear flap", "black rubber", (0.60, AXLES + 0.475, 0.24), (0.885, AXLES + 0.487, 0.60), 0.004, True)
    below(AXLES, 3.78, (2.2, 3.25, 3.7), (FRONT_TRACK, REAR_TRACK), TYRE)
    box("fuel tank", "dark", (-0.36, 3.05, 0.48), (0.36, 3.65, 0.72), 0.05)
    box("exhaust box", "dark metal", (-0.62, 1.55, 0.50), (-0.45, 2.10, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.53, 2.05, 0.56), (-0.53, 2.35, 0.64), (-0.50, 2.75, 0.76), (-0.52, 3.20, 0.60), (-0.60, 3.60, 0.47), (-0.62, 3.90, 0.43)], ring(0.030, 16))
    wheels(AXLES)


build("wagon_70", parts)
