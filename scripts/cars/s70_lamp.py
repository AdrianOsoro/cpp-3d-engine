"""The 70 series' round headlamp: a smooth bowl with a shelf across its middle, and round it the day light, ten lit blocks with bows of
small prisms between them. Its lengths are from photographs of the car."""
import numpy as np

from panels import box, keep, panel, rounded, turned
from s70_skin import front

AHEAD = (0, -1, 0)
EYE, EYE_HIGH, HOLE = 0.593, 0.960, 0.1012  # where the headlamps are, and the radius of the hole for them
BLOCKS, BLOCK_IN, BLOCK_OUT, BLOCK_WIDE = 10, 0.0680, 0.0915, 0.0165  # the lit blocks of the day light
BOW_IN, BOW_OUT = 0.0800, 0.0955  # and the bows between them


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
    panel("lamp floor", "mirror", lambda xz: np.stack([xz[:, 0], at[1] + 0.022 + 0.036 * np.clip((xz[:, 1] - at[2] + 0.0765) / 0.0765, 0, 1), xz[:, 1]], 1), floor, AHEAD, roll=0.001, deep=0.002, cell=0.012)
    box("lamp shelf", "gloss black", at + (-0.074, 0.020, -0.007), at + (0.074, 0.060, 0.002), 0.002)
    box("lamp light", "chrome", at + (-0.026, 0.020, -0.008), at + (0.026, 0.060, 0.030), 0.007)
    box("lamp light's eye", "frosted", at + (-0.022, 0.0175, -0.004), at + (0.022, 0.030, 0.026), 0.005)


def day_light(middle):
    """Between lit blocks lie bows full of small pyramids, that throw all light back."""
    turn = 2 * np.pi / BLOCKS
    half = turn / 2 - BLOCK_WIDE / 2 / BOW_OUT - 0.022
    for k in range(BLOCKS):
        there = (k + 0.5) * turn + np.linspace(-half, half, 12)
        bow = rounded(np.concatenate([around(middle, BOW_OUT, there), around(middle, BOW_IN, there[::-1])]), 0.0012)
        panel("day light's bow", "frosted", front(0.0055), bow, AHEAD, roll=0.0012, deep=0.010, cell=0.02)
        pyramids(middle, (k + 0.5) * turn, half - 0.012)
        for length, wide, stuff, back in ((0.0, 0.0, "lamp bowl", 0.003), (0.0022, 0.0022, "day light", 0.001)):
            half_wide = BLOCK_WIDE / 2 - wide
            out, aside = around(np.zeros(2), 1.0, k * turn + np.array([0, np.pi / 2]))
            corners = [out * along + aside * side for along, side in ((BLOCK_IN + length, -0.88 * half_wide), (BLOCK_OUT - length, -half_wide), (BLOCK_OUT - length, half_wide), (BLOCK_IN + length, 0.88 * half_wide))]
            panel("day light's block", stuff, front(back), rounded(middle + np.array(corners), 0.0010), AHEAD, roll=0.0010, deep=0.014 - back, cell=0.02)


def pyramids(middle, angle, half, rows=4, columns=13):
    radii, angles = np.linspace(BOW_IN + 0.001, BOW_OUT - 0.001, rows + 1), angle + np.linspace(-half, half, columns + 1)
    foot = np.concatenate([around(middle, r, angles) for r in radii])
    tip = np.concatenate([around(middle, r, (angles[:-1] + angles[1:]) / 2) for r in (radii[:-1] + radii[1:]) / 2])
    faces = []
    for i in range(rows):
        for j in range(columns):
            a, b = i * (columns + 1) + j, (i + 1) * (columns + 1) + j
            corners, top = (a, b, b + 1, a + 1), len(foot) + i * columns + j
            faces += [(p, q, top) for p, q in zip(corners, corners[1:] + corners[:1])]
    keep("day light's prisms", "bright alloy", np.concatenate([front(0.0050)(foot), front(0.0022)(tip)]), faces)
