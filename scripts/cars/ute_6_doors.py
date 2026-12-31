"""The doors of the square-nosed ute with their windows and handles. Traced from a photograph of its side whose camera was worked out, to about a centimetre."""
import numpy as np

from cab import LEFT
from cabin import window
from panels import grown, panel, ring, rounded, sweep, turned
from round_skin import smooth
from ute_6_nose import DOOR
from ute_6_skin import GAP, HOLLOW, side

TOP = [(0.872, 1.498), (1.005, 1.580), (1.139, 1.644), (1.275, 1.690), (1.412, 1.716), (1.578, 1.733), (1.753, 1.743)]  # the front door's upper edge
BACK = [(2.110, 1.753), (2.400, 1.750), (2.535, 1.732), (2.584, 1.632), (2.602, 1.507), (2.611, 1.369), (2.611, 1.234), (2.602, 1.072), (2.589, 0.854), (2.574, 0.716), (2.548, 0.600), (2.436, 0.540)]  # the rear one's upper and hind edge
BETWEEN = [(1.756, 0.528), (1.732, 0.706), (1.720, 0.895), (1.716, 1.107), (1.726, 1.304), (1.753, 1.743)]
FRONT_GLASS = rounded([(0.856, 1.430), (1.004, 1.529), (1.138, 1.592), (1.274, 1.640), (1.411, 1.670), (1.548, 1.687), (1.657, 1.695), (1.618, 1.310), (0.866, 1.279)], [0.02, 0.4, 0.4, 0.4, 0.4, 0.4, 0.018, 0.018, 0.02])
REAR_GLASS = rounded([(1.844, 1.706), (2.109, 1.713), (2.478, 1.702), (2.501, 1.587), (2.493, 1.462), (2.470, 1.410), (2.396, 1.366), (2.295, 1.338), (1.819, 1.319)], [0.018, 0.5, 0.03, 0.4, 0.2, 0.08, 0.12, 0.3, 0.018])


HANDLES = [(1.513, 1.151), (2.416, 1.175)]  # their middles, (y, z)


def _cup(k, share, points=40):  # the outline of the hollow behind a handle, at a share of its size
    t = np.linspace(0, 2 * np.pi, points, endpoint=False)
    square = lambda c: np.sign(c) * np.abs(c) ** 0.62  # noqa: E731
    return np.array(HANDLES[k]) + (-0.011, 0.002) + share * np.column_stack([0.064 * square(np.cos(t)), 0.046 * square(np.sin(t))])


def with_cups(uv):  # the skin with a hollow for the fingers behind each handle
    deep = np.zeros(len(uv))
    for k in range(len(HANDLES)):
        a = (uv - HANDLES[k] - (-0.011, 0.002)) / (0.064, 0.046)
        far = (np.abs(a) ** (2 / 0.62)).sum(1) ** 0.31
        deep += 0.020 * smooth((1 - far) / 0.42)
    return side(uv) - np.column_stack([deep, np.zeros((len(uv), 2))])


def bends():  # where the metal bends sharply: the crease across both doors, and round the cups
    ys = np.linspace(0.76, 2.50, 200)
    lines = [np.column_stack([ys, HOLLOW(ys)]), *(np.vstack([c, c[:1]]) for k in range(2) for c in (_cup(k, 1.0), _cup(k, 0.80), _cup(k, 0.60)))]
    return [(a, b) for line in lines for a, b in zip(line[:-1], line[1:])]


def handle(y, z):
    """A flat bow over the cup, which ends in black rubber ahead."""
    at = side(np.array([(y, z)]))[0]
    for stuff, fore, aft, out in (("paint", -0.120, 0.134, 0.0), ("black rubber", -0.134, -0.100, -0.004)):
        t = np.linspace(fore, aft, 40)
        ends = np.abs(t / 0.134)
        path = np.stack([at[0] - 0.012 + out + 0.045 * (1 - ends ** 9), y + t, z + 0.030 * t], 1)
        sweep("handle", stuff, path, ring(0.0225, 24, 0.55), LEFT, mirror=True)


def doors():
    front = rounded([*DOOR, *TOP, *BETWEEN[-2::-1]], [0.05, 0.12, 0.4, 0.4, 0.4, 0.4, 0.2, 0.12, *[0.4] * 6, 0.008, *[0.4] * 4, 0.008])
    rear = rounded([*BETWEEN, *BACK], [0.008, *[0.4] * 4, 0.008, 0.5, 0.5, 0.05, 0.2, *[0.4] * 6, 0.09, 0.03])
    folds = bends()
    for name, line, hole in (("front door", front, FRONT_GLASS), ("rear door", rear, REAR_GLASS)):
        panel(name, "paint", with_cups, grown(line, -GAP), LEFT, [hole], cell=0.013, folds=folds, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.012)
    # The broad post between the windows is black, and so is the foot of the mirror.
    for line in ([(1.6170, 1.3115), (1.7236, 1.3160), (1.7492, 1.7150), (1.6560, 1.7000)], [(1.7293, 1.3160), (1.8200, 1.3185), (1.8450, 1.7120), (1.7552, 1.7150)]):
        panel("black post", "gloss black", side, rounded(line, 0.006), LEFT, roll=0.002, deep=0.004, sunk=-0.0012, cell=0.03, mirror=True)
    panel("rear window bar", "black rubber", side, rounded([(2.392, 1.376), (2.412, 1.386), (2.440, 1.694), (2.420, 1.696)], 0.004), LEFT, roll=0.002, sunk=0.004, mirror=True)
    panel("mirror foot", "black plastic", side, rounded([(0.722, 1.256), (0.738, 1.318), (0.775, 1.368), (0.852, 1.430), (0.861, 1.283)], 0.012), LEFT, roll=0.003, deep=0.006, sunk=-0.0015, mirror=True)
    belt = np.array([(0.86, 1.270), (1.62, 1.301), (1.82, 1.310), (2.30, 1.330), (2.40, 1.358), (2.468, 1.400)])
    ys = np.linspace(0.86, 2.465, 60)
    sweep("belt", "gloss black", side(np.column_stack([ys, np.interp(ys, *belt.T)])) + (0.001, 0, 0), [(-0.006, -0.004), (0.006, -0.004), (0.006, 0.004), (-0.006, 0.004)], LEFT, mirror=True)
    for middle in HANDLES:
        handle(*middle)
    turned("lock", "chrome", side(np.array([(1.614, 1.153)]))[0] + (0.0455, 0, 0), LEFT, [(0, 0.0105), (0.003, 0.0105), (0.004, 0.009), (0.004, 0)], 20, True)
