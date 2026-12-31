"""The back of the 70 series' wagon: two doors of unequal width, the spare wheel on the wide one, and what is on them.
Measured in three photographs of one Australian car: from behind, from the side and from between, whose cameras were worked out together."""
import numpy as np

from panels import box, grown, panel, ring, rounded, turned
from cabin import window
from s70_body import TYRE, WIDE
from s70_skin import GAP, half_wide
from wheels import five_windows, hung

BACK, ROUND = 3.720, 0.07  # y of the back doors; radius of the corners between side and back
SPLIT = 0.135  # x of the line between the doors
HINDWARDS = (0, 1, 0)
BELT = 1.250  # the height above which everything leans inwards


def leans(z):  # above the belt the back leans forward
    return 0.150 * (np.sqrt((z - BELT) ** 2 + 0.015 ** 2) + z - BELT)


def part_of_lean(u):  # how much of it the sides take over, towards the back
    return np.clip((u - 2.9) / (BACK - 2.9), 0, 1)


def quarter(uv):  # like side(), but round the corner to the back
    u, z = uv[:, 0], uv[:, 1]
    turn = np.clip((u - (BACK - ROUND)) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - (BACK - ROUND) - ROUND * np.pi / 2, 0)
    y = np.where(turn > 0, BACK - ROUND + ROUND * np.sin(turn), u)
    narrower = 0.012 * np.clip((u - 3.0) / (BACK - 3.0), 0, 1) ** 2
    return np.stack([half_wide(z) - narrower - ROUND * (1 - np.cos(turn)) - beyond, y - leans(z) * part_of_lean(u), z], 1)


def door_end(z):
    return 0.718 - 0.167 * np.maximum(np.asarray(z, float) - BELT, 0)


def on_side(places):
    """Outlines as they were measured, (y, z), turned into places on quarter()."""
    places = np.array(places, float)
    u = places[:, 0].copy()
    for _ in range(12):
        u = places[:, 0] + leans(places[:, 1]) * part_of_lean(u)
    return np.column_stack([u, places[:, 1]])


def up_to(x, z):  # the u at which quarter() has come round the corner as far as x
    return BACK - ROUND + ROUND * np.pi / 2 + float(half_wide(np.float64(z))) - 0.012 - ROUND - x


def back(uv):  # (x, z)
    x, z = uv[:, 0], uv[:, 1]
    bend = lambda at: 0.006 / (1 + np.exp((z - at) / 0.004))  # noqa: E731
    return np.stack([x, BACK - leans(z) - 0.012 * (x / 0.7) ** 2 + bend(1.246) + bend(1.112), z], 1)


def back_doors():
    low, high = 0.654, 1.792
    zs = np.concatenate([np.linspace(low, 1.23, 8), np.linspace(1.262, high, 8)])
    outer = [(float(door_end(z)), z) for z in zs]
    for name, b, near in (("left", 1, SPLIT + 0.034), ("right", -1, SPLIT - 0.013)):
        line = np.array([(SPLIT, low), *[(b * x, z) for x, z in outer], (SPLIT, high)])
        line = rounded(line, [0.012, 0.03, *[1.0] * (len(outer) - 2), 0.04, 0.012], 0.03)
        hole = rounded([(near, 1.257), (b * 0.672, 1.257), (b * 0.587, 1.754), (near, 1.754)], 0.036)
        panel(name + " back door", "paint", back, grown(line, -GAP), HINDWARDS, [hole], cell=0.03, creases=(1.112, 1.246))
        window(name + " back window", back, hole, HINDWARDS, clear="glass", frame=0.025)
        for z in (0.7765, 1.1495):
            for foot in (z - 0.056, z + 0.027):  # two knuckles, and the door's own plate between them
                box("back hinge", "black plastic", (b * 0.7115 - 0.012, BACK - 0.030, foot), (b * 0.7115 + 0.012, BACK + 0.016, foot + 0.029), 0.005)
            box("back hinge plate", "paint", (b * 0.7095 - 0.0095, BACK - 0.030, z - 0.0265), (b * 0.7095 + 0.0095, BACK + 0.013, z + 0.0265), 0.003)
    on_the_narrow_door()
    line = rounded([(-0.615, high - 0.004), (0.615, high - 0.004), (0.610, 1.822), (-0.610, 1.822)], 0.005)
    panel("over the back doors", "paint", back, line, HINDWARDS, roll=0.002, sunk=0.012)
    # High up, the third brake lamp.
    box("high lamp", "gloss black", (-0.262, 3.440, 1.813), (0.262, 3.556, 1.853), 0.012)
    box("high lamp glass", "dark red lamp", (-0.206, 3.540, 1.826), (0.206, 3.5605, 1.842), 0.006)


def on_the_narrow_door():
    """Handle, lock, the garnish with the lamps for the plate, the plate."""
    at = lambda x, z: back(np.array([[x, z]]))[0]  # noqa: E731
    box("back handle frame", "chrome", at(0.193, 1.169) + (0, -0.010, 0), at(0.357, 1.205) + (0, 0.010, 0), 0.006)
    box("back handle gap", "dark", at(0.221, 1.1700) + (0, 0.004, 0), at(0.328, 1.1990) + (0, 0.0105, 0), 0.001)
    box("back handle", "chrome", at(0.224, 1.1725) + (0, 0.006, 0), at(0.325, 1.1970) + (0, 0.018, 0), 0.005)
    turned("back lock ring", "satin", at(0.242, 1.093), HINDWARDS, [(0, 0.0185), (0.003, 0.0185), (0.004, 0.016), (0.004, 0.0)], 24)
    turned("back lock", "chrome", at(0.242, 1.093), HINDWARDS, [(0, 0.015), (0.004, 0.015), (0.006, 0.012), (0.006, 0.0)], 24)
    flat = lambda xz: np.column_stack([xz[:, 0], np.full(len(xz), BACK + 0.046), xz[:, 1]])  # noqa: E731
    whole = rounded([(0.229, 0.959), (0.602, 0.959), (0.602, 0.994), (0.561, 1.034), (0.272, 1.034), (0.229, 0.997)], 0.008)
    panel("garnish", "gloss black", flat, whole, HINDWARDS, roll=0.008, deep=0.045)
    panel("garnish's bright part", "chrome", flat, rounded([(0.271, 0.963), (0.563, 0.963), (0.563, 1.029), (0.271, 1.029)], 0.006), HINDWARDS, roll=0.004, sunk=-0.003, deep=0.010)
    panel("garnish's field", "gloss black", flat, rounded([(0.279, 0.971), (0.558, 0.971), (0.558, 0.999), (0.279, 0.999)], 0.004), HINDWARDS, roll=0.001, sunk=-0.0045, deep=0.004)
    box("back camera", "gloss black", (0.394, BACK + 0.010, 0.944), (0.439, BACK + 0.036, 0.961), 0.005)
    box("rear plate", "plate", (0.235, BACK + 0.012, 0.788), (0.607, BACK + 0.020, 0.921), 0.003)


def spare_wheel():
    """On the wide door, over the foot of its window."""
    at = np.array([-0.277, BACK + 0.243, 1.072])
    hung(at, lambda: five_windows(np.zeros(3), 1, TYRE, WIDE, nuts=(0, 2, 4)))
    turned("spare carrier", "dark metal", (at[0], BACK - 0.005, at[2]), HINDWARDS, [(0, 0.150), (0.030, 0.150), (0.045, 0.095), (0.213, 0.095), (0.213, 0.0)], 48)
    for x, z in ((-0.085, -0.17), (0.085, -0.17), (-0.085, 0.10), (0.085, 0.10)):
        box("spare foot", "dark metal", (at[0] + x - 0.03, BACK - 0.005, at[2] + z - 0.035), (at[0] + x + 0.03, BACK + 0.030, at[2] + z + 0.035), 0.006)
