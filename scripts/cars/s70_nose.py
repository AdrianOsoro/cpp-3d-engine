"""The wings and the bonnet that all cars of the 70 series share, and the whole front put together. The edges were traced in photographs of four such cars."""
import numpy as np

from panels import grown, looks, panel, rounded, sweep, turned
from s70_bumper import bumper
from s70_face import FACE_HIGH, HUMP, HUMP_LOW, HUMP_WIDE, face
from s70_skin import ARCH, CREASES, FALL, FRONT_SEAM, GAP, LEFT, NOSE, NOSE_WIDE, SHELF, TOP, WINGS, bonnet, bonnet_bends, bonnet_down_to, corner, shelf, wing, wing_edge, wing_high

LAMP = [(-0.561, 0.912), (-0.480, 0.944), (-0.452, 0.985), (-0.452, 1.066), (-0.564, 1.072)]  # the indicator's housing, and its glass
GLASS = [(-0.548, 0.936), (-0.477, 0.963), (-0.464, 0.990), (-0.464, 1.046), (-0.550, 1.048)]


def boxed(uv):  # the wing's box without its shelf: there the indicator goes on straight up
    low = np.minimum(uv[:, 1], shelf(uv[:, 0]) - SHELF - 0.004)
    return wing(np.column_stack([uv[:, 0], low])) + np.column_stack([np.zeros((len(uv), 2)), uv[:, 1] - low])


def wings():
    end = -0.606  # there its slanting face meets the chin and the bonnet, in one upright line
    top = lambda y: wing_high(y) - TOP + TOP * np.pi / 2 - 0.006  # noqa: E731
    upper = [(y, top(max(y, WINGS))) for y in np.linspace(FRONT_SEAM[-1][0] + 0.002, end, 24)]
    line = rounded([*FRONT_SEAM, *upper, (end, 0.777), (-0.425, 0.787), *ARCH[::-1][1:]], [0.03, 0.05, *[0.1] * 3, 0.006, 0.006, 0.02, 0.012, *[0.5] * 22, 0.012, 0.006, 0.02, *[0.09] * 3, 0.02])
    lamp, glass = rounded(LAMP, [0.006, 0.03, 0.03, 0.016, 0.014], 0.02), rounded(GLASS, [0.006, 0.02, 0.015, 0.008, 0.008], 0.02)
    bends = [((y, shelf(y) - down), (to, shelf(to) - down)) for down in (0, SHELF) for y, to in ((-0.55, 0.42), (0.42, 0.67))]
    bends += [((FALL[1][0], FALL[1][1] + up), (FALL[0][0], FALL[0][1] + up)) for up in (-0.010, 0.010)]
    bends.append(((corner(0.80), 0.80), (corner(1.03), 1.03)))
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, deep=0.055, cell=0.016, creases=CREASES, folds=bends, mirror=True)  # folded in deep: beside the bonnet one sees it
    facing = (0.8, -0.6, 0)
    for z in (1.008, 1.030):  # the screws that hold the glass
        at, ahead = boxed(np.array([(-0.473, z)]))[0], np.array([0.72, -0.69, 0])
        turned("indicator screw", "dark", at + 0.006 * ahead, ahead, [(0, 0.0050), (0.002, 0.0050), (0.002, 0.0)], 16, True)
    panel("indicator housing", "black plastic", boxed, lamp, facing, [grown(glass, 0.002)], roll=0.0035, sunk=-0.010, deep=0.05, cell=0.015, mirror=True)
    panel("indicator", "amber", boxed, glass, facing, roll=0.005, sunk=-0.007, cell=0.015, mirror=True)
    low, high = (lambda y: np.interp(y, [y for y, _ in GLASS[:3]], [z for _, z in GLASS[:3]])), GLASS[-1][1] - 0.006
    ribs = [[(y, low(y) + 0.006), (y, high)] for y in np.arange(GLASS[0][0] + 0.010, GLASS[2][0] - 0.004, 0.0055)]
    ribs += [[(GLASS[0][0] + 0.009, z), (GLASS[2][0] - 0.006, z)] for z in np.arange(0.996, high, 0.0085)]
    for rib in ribs:  # pressed into the glass
        line = np.linspace(*rib, 12)
        sweep("indicator rib", "amber", boxed(line) + 0.0070 * looks(boxed, line, facing)[0], [(-0.0022, -0.0012), (0.0022, -0.0012), (0.0, 0.0022)], facing, mirror=True)
    pane = rounded([(0.515, 0.824), (0.630, 0.824), (0.630, 0.897), (0.492, 0.897), (0.492, 0.846)], [0.004, 0.005, 0.005, 0.005, 0.004])
    panel("side lamp rim", "black rubber", wing, grown(pane, 0.0025), LEFT, roll=0.002, sunk=-0.006, deep=0.020, mirror=True)
    panel("side lamp", "amber", wing, pane, LEFT, roll=0.004, sunk=-0.018, deep=0.014, mirror=True)
    for y in np.arange(0.522, 0.606, 0.0085):  # ribbed within
        sweep("side lamp rib", "amber", wing(np.array([(y, 0.830), (y, 0.891)])) + (0.018, 0, 0), [(-0.0016, -0.001), (0.0016, -0.001), (0.0, 0.0010)], LEFT, mirror=True)
    for y in (0.505, 0.619):
        at = wing(np.array([[y, 0.862]]))[0] + (0.0175, 0, 0)
        turned("side lamp screw", "dark", at, LEFT, [(0, 0.0055), (0.002, 0.0055), (0.002, 0.0)], 16, True)


def hood():
    ys = np.linspace(0.605, NOSE + 0.17, 17)
    sides = [(wing_edge(y) - 0.002, y) for y in ys]
    sides.append((NOSE_WIDE - 0.001, bonnet_down_to(np.array([NOSE_WIDE]), 1.180)[0]))
    xs = np.array([NOSE_WIDE - 0.001, *(NOSE_WIDE - np.array([0.003, 0.007, 0.012, 0.018, 0.026, 0.038])), 0.66, 0.60, 0.50, HUMP_LOW, HUMP_WIDE, 0.24, 0.12, 0.0])
    low = [(x, bonnet_down_to(np.array([x]), HUMP + 0.006 if x < HUMP_LOW - 0.01 else FACE_HIGH + 0.005 - 0.008 * np.clip((x - NOSE_WIDE + 0.030) / 0.024, 0, 1))[0]) for x in xs]
    half = [*sides, *low]
    line = rounded([*half, *[(-x, y) for x, y in half[-2::-1]]], [0.02, *[0.4] * 16, 0.03, 0.004, *[0.0] * 6, *[0.1] * 3, 0.02, 0.02, *[0.4] * 5, 0.02, 0.02, *[0.1] * 3, *[0.0] * 6, 0.004, 0.03, *[0.4] * 16, 0.02], 0.02)
    panel("bonnet", "paint", bonnet, grown(line, -GAP), (0, -0.5, 1), deep=0.045, cell=0.018, folds=bonnet_bends())


def nose():
    for build in (wings, hood, face, bumper):
        build()
