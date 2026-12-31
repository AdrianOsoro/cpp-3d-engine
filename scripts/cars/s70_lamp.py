"""The 70 series' round headlamp: a smooth bowl with a shelf across its middle, and round it the day light, a frosted ring with teeth that look inwards and
ribbed pieces behind it. Its lengths are from photographs of the car."""
import numpy as np

from panels import box, circle, panel, rounded, sweep, turned
from s70_skin import front

AHEAD = (0, -1, 0)
EYE, EYE_HIGH, HOLE = 0.593, 0.960, 0.1012  # where the headlamps are, and the radius of the hole for them
RING_IN, RING_OUT, TOOTH_END, TOOTH_WIDE = 0.076, 0.085, 0.065, 0.013
PIECE_IN, PIECE_OUT, PIECE_GAP = 0.0862, 0.0955, 0.010
TEETH, RIBS = 10, 9  # teeth of the ring, with as many pieces between them, and ribs on each piece


def around(middle, radius, angles):
    return middle + radius * np.stack([np.cos(angles), np.sin(angles)], 1)


def headlamp(s):
    middle = np.array([s * EYE, EYE_HIGH])
    at = front(0.004)(middle[None])[0]
    turned("lamp rim", "gloss black", at, AHEAD, [(-0.03, 0.1018), (0.006, 0.1018), (0.010, 0.0995), (0.010, 0.0966), (-0.030, 0.0962)], 72)
    bowl(at)
    day_light(middle)
    turned("lamp cover", "clear", at, AHEAD, [(0.010, 0.0983), (0.016, 0.093), (0.023, 0.068), (0.027, 0.034), (0.028, 0.0)], 72)


def bowl(at):
    turned("lamp back", "gloss black", at, AHEAD, [(-0.014, 0.0964), (-0.016, 0.0800), (-0.018, 0.0775)], 72)
    turned("lamp bowl", "mirror", at, AHEAD, [(-0.018, 0.0775), (-0.030, 0.0725), (-0.042, 0.064), (-0.052, 0.052), (-0.060, 0.036), (-0.064, 0.018), (-0.065, 0.0)], 80)
    half = np.linspace(np.pi + 0.10, 2 * np.pi - 0.10, 24)
    floor = around(np.array([at[0], at[2]]), 0.0765, half)
    panel("lamp floor", "smoky", lambda xz: np.stack([xz[:, 0], at[1] + 0.022 + 0.036 * np.clip((xz[:, 1] - at[2] + 0.0765) / 0.0765, 0, 1), xz[:, 1]], 1), floor, AHEAD, roll=0.001, deep=0.002, cell=0.012)
    box("lamp shelf", "gloss black", at + (-0.074, 0.020, -0.007), at + (0.074, 0.060, 0.002), 0.002)
    box("lamp light", "chrome", at + (-0.013, 0.026, 0.002), at + (0.013, 0.058, 0.015), 0.004)
    box("lamp light's eye", "lens", at + (-0.008, 0.0245, 0.005), at + (0.008, 0.030, 0.012), 0.002)


def day_light(middle):
    turn = 2 * np.pi / TEETH
    inner = []
    for k in range(TEETH):
        half, tip = TOOTH_WIDE / 2 / RING_IN, 0.46 * TOOTH_WIDE / TOOTH_END
        inner += [around(middle, RING_IN, np.linspace(k * turn - turn + half, k * turn - half, 9)), around(middle, TOOTH_END, k * turn + np.array([-tip, tip]))]
    inner = rounded(np.concatenate(inner), 0.0012)
    panel("day light", "frosted", front(0.002), circle(middle, RING_OUT), AHEAD, [inner], roll=0.0016, deep=0.013, cell=0.02)
    for k in range(TEETH):
        half = turn / 2 - PIECE_GAP / 2 / PIECE_OUT
        there = (k + 0.5) * turn + np.linspace(-half, half, 12)
        line = rounded(np.concatenate([around(middle, PIECE_OUT, there), around(middle, PIECE_IN, there[::-1])]), 0.001)
        panel("day light's piece", "smoky", front(0.008), line, AHEAD, roll=0.0012, deep=0.008, cell=0.02)
        for angle in (k + 0.5) * turn + np.linspace(-half, half, RIBS + 2)[1:-1]:
            rib = around(middle, np.array([[PIECE_IN + 0.0015], [PIECE_OUT - 0.0015]]), np.full(2, angle))
            sweep("day light's rib", "frosted", front(0.0075)(rib), [(-0.0008, -0.001), (0.0008, -0.001), (0.0005, 0.001), (-0.0005, 0.001)], AHEAD)
