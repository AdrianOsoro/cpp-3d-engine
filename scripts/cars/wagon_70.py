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
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, WIDE, doors, flare, front_arches, top, windscreen  # noqa: E402
from s70_nose import nose  # noqa: E402
from s70_outside import antenna, broad_mirrors, snorkel, steps, wheels  # noqa: E402
from s70_skin import CREASES, GAP, LEFT, half_wide  # noqa: E402
from studio import build  # noqa: E402
from wheels import five_windows, hung  # noqa: E402

AXLES, BACK, ROUND = 2.73, 3.80, 0.07  # y of the rear axle and of the back doors; radius of the corners between side and back
REAR_ARCH = [(AXLES + 0.487, 0.55), (AXLES + 0.475, 0.735), (AXLES + 0.340, 0.973), (AXLES - 0.310, 0.970), (AXLES - 0.420, 0.840), (AXLES - 0.520, 0.680), (AXLES - 0.630, 0.475)]
HIND = [*REAR_ARCH[:2:-1], (2.632, 0.972), (2.632, 1.829)]  # the rear door: the rubber over the wheel lies on its corner
SPLIT = 0.235  # x of the line between the back doors


def leans(z):  # above the belt the back leans forward
    return 0.085 * (np.sqrt((z - 1.27) ** 2 + 0.02 ** 2) + z - 1.27)


def quarter(uv):  # like side(), but round the corner to the back
    u, z = uv[:, 0], uv[:, 1]
    turn = np.clip((u - (BACK - ROUND)) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - (BACK - ROUND) - ROUND * np.pi / 2, 0)
    y = np.where(turn > 0, BACK - ROUND + ROUND * np.sin(turn), u)
    return np.stack([half_wide(z) - ROUND * (1 - np.cos(turn)) - beyond, y - leans(z) * np.clip((u - 2.9) / (BACK - 2.9), 0, 1), z], 1)


def back(uv):  # (x, z)
    x, z = uv[:, 0], uv[:, 1]
    pressed = 0.007 / (1 + np.exp((np.abs(z - 0.86) - 0.13) / 0.006))  # a field that stands out a little
    return np.stack([x, BACK + 0.004 - leans(z) - 0.012 * (x / 0.7) ** 2 + pressed, z], 1)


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


def back_doors():
    edge = lambda z: float(half_wide(z)) - ROUND + 0.006  # noqa: E731
    low, high = 0.565, 1.850
    zs = np.concatenate([np.linspace(low, 1.25, 8), np.linspace(1.29, high, 8)])
    outer = [(min(edge(z), 0.768), z) for z in zs]
    for name, a, b in (("left", SPLIT, 1), ("right", SPLIT, -1)):
        line = np.array([(a, low), *[(b * x, z) for x, z in outer], (a, high)])
        line = rounded(line, [0.012, 0.03, *[1.0] * (len(outer) - 2), 0.04, 0.012], 0.03)
        foot, head = edge(1.31) - 0.055, edge(1.78) - 0.050
        near = a + b * 0.055
        hole = rounded([(near, 1.315), (b * foot, 1.315), (b * head, 1.775), (near, 1.775)], 0.035)
        panel(name + " back door", "paint", back, grown(line, -GAP), (0, 1, 0), [hole], cell=0.03, creases=(0.73, 0.99, 1.27))
        window(name + " back window", back, hole, (0, 1, 0), clear="dark glass", frame=0.024)
        # The dark line across, and what holds the doors.
        ends = sorted((a + b * 0.012, b * 0.745))
        xs = np.linspace(*ends, 14)
        sweep("back moulding", "black plastic", back(np.stack([xs, np.full(14, 1.150)], 1)), [(-0.011, -0.004), (0.011, -0.004), (0.009, 0.005), (-0.009, 0.005)], (0, 1, 0))
        for z in (0.70, 1.02, 1.20):
            box("back hinge", "black plastic", (b * 0.757 - 0.017, BACK - 0.030, z - 0.045), (b * 0.757 + 0.017, BACK + 0.012, z + 0.045), 0.006)
    # On the narrow door: handle, lock, the lamp over the plate, the plate.
    at = lambda x, z: back(np.array([[x, z]]))[0]  # noqa: E731
    panel("back handle hollow", "black plastic", back, rounded([(0.275, 1.190), (0.415, 1.190), (0.415, 1.255), (0.275, 1.255)], 0.012), (0, 1, 0), roll=0.002, sunk=-0.0015)
    box("back handle", "chrome", at(0.283, 1.212) + (0, -0.004, 0), at(0.407, 1.246) + (0, 0.018, 0), 0.007)
    turned("back lock", "chrome", at(0.33, 1.105), (0, 1, 0), [(0, 0.012), (0.004, 0.012), (0.006, 0.009), (0.006, 0)], 20)
    box("plate lamp", "black plastic", (0.325, BACK - 0.01, 0.985), (0.685, BACK + 0.034, 1.040), 0.010)
    box("plate lamp bar", "chrome", (0.350, BACK + 0.026, 0.994), (0.640, BACK + 0.038, 1.030), 0.004)
    box("rear plate", "plate", (0.319, BACK + 0.008, 0.838), (0.691, BACK + 0.018, 0.972), 0.003)
    # On the wide one: the wiper.
    turned("back wiper foot", "black plastic", at(0.10, 1.232), (0, 1, 0), [(0, 0.022), (0.022, 0.020), (0.030, 0.012), (0.030, 0)], 24)
    arm = [at(0.10, 1.232) + (0, 0.024, 0), at(0.01, 1.32) + (0, 0.026, 0), at(-0.10, 1.40) + (0, 0.022, 0)]
    sweep("back wiper", "black plastic", arm, ring(0.007, 8), (0, 1, 0))
    sweep("back wiper blade", "black rubber", [at(0.06, 1.385) + (0, 0.010, 0), at(-0.10, 1.40) + (0, 0.012, 0), at(-0.30, 1.40) + (0, 0.010, 0)], [(-0.005, -0.008), (0.005, -0.008), (0.005, 0.008), (-0.005, 0.008)], (0, 1, 0))
    line = rounded([(-0.60, high - 0.004), (0.60, high - 0.004), (0.585, 1.900), (-0.585, 1.900)], 0.005)
    panel("over the back doors", "paint", back, line, (0, 1, 0), roll=0.002, sunk=0.012)
    # High up, the third brake lamp.
    box("high lamp", "black plastic", (-0.20, 3.635, 1.866), (0.20, 3.715, 1.894), 0.010)
    box("high lamp glass", "red lamp", (-0.19, 3.700, 1.871), (0.19, 3.722, 1.889), 0.006)


def spare_wheel():
    """On the wide door, over the foot of its window; it reaches a little past the line between the doors."""
    at = np.array([-0.120, BACK + 0.178, 1.095])
    hung(at, lambda: five_windows(np.zeros(3), 1, TYRE, WIDE))
    turned("spare carrier", "dark metal", (at[0], BACK - 0.005, at[2]), (0, 1, 0), [(0, 0.150), (0.030, 0.150), (0.045, 0.095), (0.150, 0.095), (0.150, 0.0)], 48)
    for x, z in ((-0.085, -0.17), (0.085, -0.17), (-0.085, 0.10), (0.085, 0.10)):
        box("spare foot", "dark metal", (at[0] + x - 0.03, BACK - 0.005, at[2] + z - 0.035), (at[0] + x + 0.03, BACK + 0.030, at[2] + z + 0.035), 0.006)


def lamps():
    far = BACK - ROUND + ROUND * np.pi / 2
    whole = rounded([(BACK - 0.105, 0.705), (far - 0.002, 0.705), (far - 0.002, 1.105), (BACK - 0.105, 1.105)], 0.016)
    panel("lamp frame", "black plastic", quarter, grown(whole, 0.007), LEFT, roll=0.003, deep=0.02, sunk=-0.003, cell=0.012, mirror=True)
    for name, stuff, a, b in (("white", "white lamp", 0.705, 0.780), ("amber", "amber", 0.783, 0.880), ("red", "red lamp", 0.883, 1.105)):
        cut = [(max(p[0], BACK - 0.105), np.clip(p[1], a, b)) for p in whole]
        cut = np.array([p for i, p in enumerate(cut) if np.linalg.norm(np.subtract(p, cut[i - 1])) > 1e-4])
        panel("tail lamp " + name, stuff, quarter, cut, LEFT, roll=0.0045, deep=0.02, sunk=-0.016, cell=0.012, mirror=True)
        for z in np.arange(a + 0.018, b - 0.010, 0.022):  # ribs in the glass
            us = np.linspace(BACK - 0.095, far - 0.012, 12)
            sweep("tail lamp rib", stuff, quarter(np.stack([us, np.full(12, z)], 1)) + (0.0145, 0.006, 0), [(-0.0025, -0.003), (0.0025, -0.003), (0.0012, 0.003), (-0.0012, 0.003)], LEFT, mirror=True)


def bumper():
    """Two ends that reach round to the wheels, and between them a deep part with steps and the tow ball."""
    last = 3.930
    line = np.array([(0.875, 3.235), (0.895, 3.32), (0.895, 3.70), (0.880, 3.82), (0.815, 3.905), (0.70, last), (0.55, last + 0.003), (0.405, last + 0.004)])
    dense = np.concatenate([[p + (q - p) * k / 4 for k in range(4)] for p, q in zip(line, line[1:])] + [[line[-1]]])
    for _ in range(4):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    path = np.column_stack([dense, np.full(len(dense), 0.590)])
    sweep("rear bumper", "black plastic", path, [(0.0, -0.105), (-0.018, -0.120), (-0.135, -0.120), (-0.135, 0.108), (-0.020, 0.108), (-0.006, 0.102), (0.0, 0.088)], mirror=True)
    box("bumper deck", "black plastic", (-0.80, BACK - 0.10, 0.655), (0.80, BACK + 0.055, 0.688), 0.008)
    box("bumper middle", "black plastic", (-0.41, BACK + 0.005, 0.500), (0.41, BACK + 0.060, 0.690), 0.010)
    for x in (-0.25, 0.25):
        box("back step", "alloy", (x - 0.140, BACK + 0.045, 0.520), (x + 0.140, last, 0.543), 0.005)
        for k in range(5):
            box("back step rib", "alloy", (x - 0.130, BACK + 0.066 + 0.013 * k, 0.541), (x + 0.130, BACK + 0.072 + 0.013 * k, 0.5455), 0.0015)
    for x in (-0.33, -0.16, 0.16, 0.33):
        turned("bumper hole", "dark", (x, BACK + 0.0605, 0.625), (0, 1, 0), [(0, 0.014), (0.0008, 0.014), (0.0008, 0)], 24)
    # In each end a lamp: the brake's and the indicator.
    skin = lambda uv: np.column_stack([uv[:, 0], np.interp(uv[:, 0], dense[::-1, 0], dense[::-1, 1]), uv[:, 1]])  # noqa: E731
    outline = rounded([(0.520, 0.535), (0.735, 0.535), (0.735, 0.645), (0.520, 0.645)], 0.014)
    panel("bumper lamp frame", "black plastic", skin, grown(outline, 0.010), (0, 1, 0), roll=0.004, sunk=-0.004, mirror=True)
    for stuff, a, b in (("red lamp", 0.526, 0.632), ("amber", 0.634, 0.729)):
        panel("bumper lamp", stuff, skin, rounded([(a, 0.541), (b, 0.541), (b, 0.639), (a, 0.639)], 0.010), (0, 1, 0), roll=0.004, deep=0.01, sunk=-0.010, mirror=True)
    box("tow tongue", "black plastic", (-0.035, BACK, 0.490), (0.035, last - 0.01, 0.520), 0.004)
    turned("tow ball", "chrome", (0, last - 0.03, 0.520), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)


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
