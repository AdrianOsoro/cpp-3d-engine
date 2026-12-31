"""The wagon of the 70 series: the nose, windscreen and doors of ute_70.py, and behind them a closed body with two back doors, the narrow one on the car's
left. Built from its outer measurements and from what photographs show; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/wagon_70.py -- FOLDER [colour=0.80,0.80,0.77] [name=WORD] [picture=1]

Makes FOLDER/wagon_70.glb, for scripts/prepare_car.py. As sold in Australia. Measures: 4.91 m long without the spare wheel, 1.87 m wide, 1.94 m high, 2.73 m between the axles."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cabin import below, inside_cab, window  # noqa: E402
from panels import box, grown, panel, ring, rounded, sweep, turned  # noqa: E402
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, doors, flare, front_arches, rubber_flap, top, windscreen  # noqa: E402
from s70_nose import nose  # noqa: E402
from s70_outside import antenna, broad_mirrors, snorkel, steps, wheels  # noqa: E402
from s70_skin import CREASES, GAP, LEFT, RAKE  # noqa: E402
from studio import build, stand_raked  # noqa: E402
from wagon_70_back import BACK, SPLIT, back, back_doors, bumper, door_end, on_side, quarter, spare_wheel, up_to  # noqa: E402
from wagon_70_lamps import FORE, HIGH, lamps  # noqa: E402

AXLES = 2.73  # y of the rear axle
REAR_ARCH = [(3.205, 0.55), (3.152, 0.690), (3.055, 0.845), (2.945, 0.922), (2.480, 0.921), (2.365, 0.855), (2.265, 0.695), (2.180, 0.475)]
ABOVE_THE_WHEEL = [(2.657, 0.9215), (2.661, 1.070), (2.657, 1.144), (2.653, 1.238), (2.610, 1.250), (2.5515, 1.792)]
HIND = [*REAR_ARCH[:3:-1], *ABOVE_THE_WHEEL]  # the rear door: the rubber over the wheel lies on its corner


def body():
    beside = lambda low, high, by: [(up_to(float(door_end(z)) + by, z), z) for z in np.linspace(low, high, round((high - low) / 0.025))]  # beside the back doors
    hind = [(FORE - 0.002, 0.60), (FORE - 0.002, HIGH + 0.004), *beside(HIGH + 0.004, 1.792, 0.0055)]  # the lamp is let in
    line = rounded([*ABOVE_THE_WHEEL[::-1], *REAR_ARCH[3::-1], *hind], [0.012, 0.006, 0.006, 0.05, 0.05, 0.003, 0.12, 0.12, 0.12, 0.01, 0.01, 0.004, *[0.0] * (len(hind) - 3), 0.012], 0.03)
    hole = on_side([(2.870, 1.294), (3.501, 1.294), (3.404, 1.743), (2.784, 1.740)])
    hole = rounded(hole, [0.045, 0.02, 0.02, 0.02])
    vent = rounded([(3.152, 1.0215), (3.403, 1.0215), (3.403, 1.1085), (3.152, 1.1085)], 0.012)
    panel("quarter", "paint", quarter, grown(line, -GAP), LEFT, [hole, vent], cell=0.025, creases=CREASES, mirror=True)
    edge = [*on_side([(2.722, 1.780), (2.764, 1.520), (2.812, 1.2575)]), *beside(1.2575, 1.780, 0.008)]
    edge = rounded(edge, [0.03, 0.3, 0.075, 0.003, *[0.0] * (len(edge) - 5), 0.004], 0.03)
    panel("quarter glass edge", "gloss black", quarter, edge, LEFT, [grown(hole, -0.004)], roll=0.0015, deep=0.004, sunk=-0.0025, cell=0.025, mirror=True)
    window("quarter window", quarter, hole, LEFT, True, "dark glass", frame=0.008)
    for y, z in ((2.752, 1.692), (2.822, 1.357)):  # what holds it
        turned("quarter glass screw", "dark", quarter(on_side([(y, z)]))[0] + (0.0025, 0, 0), LEFT, [(0, 0.006), (0.003, 0.006), (0.003, 0.0)], 16, True)
    panel("vent", "black plastic", quarter, grown(vent, -0.002), LEFT, roll=0.003, sunk=0.006, mirror=True)
    for z in (1.042, 1.065, 1.088):
        sweep("vent bar", "black plastic", quarter(np.stack([np.linspace(3.205, 3.389, 6), np.full(6, z)], 1)), [(-0.004, -0.006), (0.004, -0.006), (0.004, 0.006), (-0.004, 0.006)], LEFT, mirror=True)
    block = rounded([(3.156, 1.026), (3.199, 1.026), (3.199, 1.104), (3.156, 1.104)], 0.008)
    panel("vent's fore part", "black plastic", quarter, block, LEFT, roll=0.004, sunk=-0.002, mirror=True)
    lid = rounded([(3.165, 0.8225), (3.321, 0.8225), (3.321, 0.981), (3.136, 0.981), (3.135, 0.847)], [0.004, 0.018, 0.018, 0.018, 0.004])  # the fuel's, on the right
    right = lambda uv: quarter(uv) * (-1, 1, 1)  # noqa: E731
    panel("fuel lid rim", "dark", right, grown(lid, 0.003), (-1, 0, 0), roll=0.0005, sunk=-0.0006)
    panel("fuel lid", "paint", right, lid, (-1, 0, 0), roll=0.002, sunk=-0.0022)
    at = right(np.array([(3.285, 0.904)]))[0] - (0.0022, 0, 0)
    turned("fuel lock ring", "satin", at, (-1, 0, 0), [(0, 0.017), (0.003, 0.017), (0.005, 0.014), (0.005, 0.0)], 24)
    turned("fuel lock", "chrome", at, (-1, 0, 0), [(0, 0.010), (0.007, 0.010), (0.008, 0.008), (0.008, 0.0)], 20)


def lining():
    """Dark behind all gaps, and what one sees through the windows."""
    holes = [rounded([(0.90, 1.250), (1.68, 1.250), (1.725, 1.752), (1.27, 1.752)], 0.02), rounded([(1.81, 1.250), (2.59, 1.250), (2.535, 1.752), (1.835, 1.752)], 0.02), rounded(on_side([(2.850, 1.280), (3.520, 1.280), (3.410, 1.752), (2.765, 1.752)]), 0.03)]
    shell = rounded([(0.56, 0.485), (2.13, 0.485), (2.28, 0.76), (2.48, 0.90), (2.98, 0.90), (3.14, 0.70), (3.20, 0.60), (3.63, 0.60), (3.63, 1.785), (1.19, 1.785), (0.75, 1.25), (0.56, 1.20)], 0.03)
    panel("liner", "dark", quarter, shell, LEFT, holes, sunk=0.020, mirror=True)
    panel("liner within", "trim", quarter, shell, (-1, 0, 0), holes, sunk=-0.024, mirror=True)
    whole = [(-0.70, 0.60), (0.70, 0.60), (0.70, 1.25), (0.60, 1.775), (-0.60, 1.775), (-0.70, 1.25)]
    holes = [rounded([(SPLIT + s * 0.04, 1.27), (s * 0.65, 1.27), (s * 0.565, 1.735), (SPLIT + s * 0.04, 1.735)], 0.02) for s in (1, -1)]
    panel("back liner", "dark", back, rounded(whole, 0.03), (0, 1, 0), holes, sunk=0.022)
    panel("back liner within", "trim", back, rounded(whole, 0.03), (0, -1, 0), holes, sunk=-0.028)
    box("behind the lamps", "dark", (0.70, FORE - 0.02, 0.62), (0.80, FORE + 0.03, HIGH + 0.02), 0.004, True)
    box("load floor", "trim", (-0.72, 2.50, 0.80), (0.72, BACK - 0.04, 0.84), 0.01)
    box("wheel house rear", "dark", (0.42, AXLES - 0.40, 0.905), (0.79, AXLES + 0.40, 0.930), 0.01, True)
    box("wheel house rear within", "dark", (0.40, AXLES - 0.48, 0.50), (0.45, AXLES + 0.46, 0.92), 0.01, True)


def parts(name):
    doors(HIND)
    nose(name)
    windscreen()
    top(BACK - 0.155)
    body()
    back_doors()
    spare_wheel()
    lamps()
    bumper()
    lining()
    inside_cab()
    front_arches()
    steps(2.168)
    snorkel()
    antenna()
    broad_mirrors()
    flare([(3.262, 0.36), (3.215, 0.545), *REAR_ARCH[1:]], (AXLES, 0.45), behind=0.385)
    rubber_flap([(0.16, 3.296), (0.214, 3.293), (0.386, 3.275), (0.460, 3.253)], 0.597, 0.905, 0.166)
    stand_raked(RAKE)
    below(AXLES, 3.78, (2.2, 3.25, 3.7), (FRONT_TRACK, REAR_TRACK), TYRE)
    box("fuel tank", "dark", (-0.36, 3.05, 0.48), (0.36, 3.65, 0.72), 0.05)
    box("exhaust box", "dark metal", (0.45, 1.55, 0.50), (0.62, 2.10, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(0.53, 2.05, 0.56), (0.53, 2.35, 0.64), (0.50, 2.75, 0.76), (0.52, 3.20, 0.60), (0.62, 3.52, 0.50), (0.70, 3.75, 0.445)], ring(0.030, 16))
    wheels(AXLES)


build("wagon_70", parts)
