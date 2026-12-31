"""The rounder ute's front bumper: a hollow with the fog lamp at each corner, a slot below the grille, small lids over the lamps' washers. Every edge was traced
from photographs onto the skin. Places are (x, z) as seen from ahead, or, round the corner, (u, z) along the skin."""
import numpy as np

from panels import both, box, grown, panel, rounded, sweep, turned
from ute_8_grille import FRAME
from ute_8_lamp import BELOW, INNER, SEAM
from ute_8_skin import CHIN, GAP, HOLLOW, LEDGE, LOW, SKIN, SPEAR, UNFOLDED, nose

across, round_nose, FORE = SKIN.across, SKIN.round_nose, (0, -1, 0)
CORNER = [(-0.247, 0.843), (-0.287, 0.862), (-0.335, 0.893), (-0.370, 0.921), (-0.392, 0.942)]  # the seam between wing and bumper, from the arch up to the lamp
FOG = [(-0.637, 0.853), (-0.584, 0.855), (-0.572, 0.840), (-0.565, 0.790), (-0.562, 0.725), (-0.565, 0.650), (-0.570, 0.612), (-0.586, 0.585), (-0.610, 0.567), (-0.650, 0.561), (-0.732, 0.566), (-0.754, 0.579), (-0.777, 0.607), (-0.784, 0.626), (-0.774, 0.647), (-0.749, 0.663), (-0.692, 0.673), (-0.667, 0.718), (-0.641, 0.767), (-0.630, 0.812)]
WINDOW = [(-0.773, 0.629), (-0.752, 0.643), (-0.627, 0.645), (-0.606, 0.650), (-0.602, 0.631), (-0.607, 0.600), (-0.630, 0.584), (-0.730, 0.582), (-0.747, 0.599)]
SLOT = [(0.265, 0.626), (0.333, 0.623), (0.363, 0.617), (0.384, 0.604), (0.399, 0.580), (0.380, 0.563), (0.256, 0.565)]
LID = [(-0.807, 0.890), (-0.743, 0.894), (-0.732, 0.868), (-0.792, 0.862)]


def ahead(points):  # from (u, z) to what across() takes
    return [(u - SKIN.ahead, z) for u, z in points]


def beside(line, by):  # the same line so much higher, square to it
    line = np.array(line)
    way = np.gradient(line, axis=0)
    return line + by * np.column_stack([-way[:, 1], way[:, 0]]) / np.linalg.norm(way, axis=1)[:, None]


def shell(arch):
    """The painted part; `arch` is its edge over the wheel, from the corner down."""
    fog = rounded(ahead(FOG), 0.006, 0.012)
    slot = rounded(round_nose(both(SLOT)), 0.008, 0.02)
    half = [*ahead([*arch[::-1], *CORNER, SEAM, *BELOW, (INNER[1], 0.932)]), *round_nose([p for p in FRAME if p[1] < 0.9215])]
    low = ahead(LOW[:0:-1])  # but for the very middle
    line = rounded([*both(half), *[(-a, z) for a, z in low], *low[::-1]], 0.005, 0.02)
    bends = [ahead(beside(fold, on)) for fold, wide in ((LEDGE[:-1], 0.022), (HOLLOW, -0.028), (CHIN, -0.028)) for on in np.linspace(0, wide, 5)]
    bends += [ahead(line) for line in SPEAR]
    bends = [pair for bend in bends for side in (bend, [(-a, v) for a, v in bend]) for pair in zip(side, side[1:])]
    panel("bumper", "paint", across, grown(line, -GAP), FORE, [slot, fog, fog[::-1] * (-1, 1)], cell=0.014, deep=0.03, folds=bends)
    lid = rounded(ahead(LID), 0.007, 0.01)
    panel("washer gap", "dark", across, grown(lid, 0.0018), FORE, sunk=-0.0004, deep=0.001, roll=0.0002, cell=0.02, mirror=True)
    panel("washer lid", "paint", across, lid, FORE, sunk=-0.002, deep=0.003, roll=0.0015, cell=0.02, mirror=True)
    return fog, slot


def fog_lamp(fog):
    window = rounded(ahead(WINDOW), 0.008, 0.012)
    panel("fog lamp frame", "gloss black", across, grown(fog, -0.001), FORE, [window], roll=0.003, deep=0.02, sunk=0.010, cell=0.015, mirror=True)
    panel("fog lamp edge", "satin", across, grown(window, 0.004), FORE, [grown(window, 0.0005)], roll=0.001, deep=0.004, sunk=0.008, cell=0.02, mirror=True)
    panel("fog lamp hollow", "dark", across, grown(fog, -0.004), FORE, sunk=0.040, cell=0.03, mirror=True)
    for s in (1, -1):
        at, way = across(np.array([(s * (-0.648 - SKIN.ahead), 0.613)]))[0], np.array([s * 0.45, -0.9, 0])
        turned("fog lamp", "chrome", at - way * 0.028, way, [(-0.02, 0.023), (0.006, 0.023), (0.008, 0.021), (0.002, 0.017), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.026, way, [(0.006, 0.021), (0.010, 0.013), (0.012, 0.0)], 32)


def in_the_slot(slot):
    panel("behind the slot", "dark", across, grown(slot, 0.01), FORE, sunk=0.05, cell=0.05)
    for z, wide in ((0.612, 0.35), (0.596, 0.37), (0.580, 0.38)):
        x = np.linspace(-wide, wide, 30)
        sweep("slot bar", "black plastic", nose(0.024)(np.column_stack([x, np.full(30, z)])), [(-0.007, -0.002), (0.007, -0.002), (0.007, 0.002), (-0.007, 0.002)], (0, 0, 1))
    front = float(nose()(np.array([(0.0, 0.60)]))[0, 1])
    box("number plate", "plate", (-0.186, front - 0.018, 0.533), (0.186, front - 0.012, 0.667), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.013, 0.529), (0.190, front + 0.03, 0.671), 0.004)


def bumper(arch):
    fog, slot = shell(arch)
    fog_lamp(fog)
    in_the_slot(slot)
    skirt = rounded(round_nose(both([(0.300, 0.510), (0.420, 0.440), (0.560, 0.412), (0.760, 0.400), (0.790, 0.384), (0.740, 0.364), (0.600, 0.370), (0.450, 0.395), (0.300, 0.440)])), 0.012)
    panel("skirt", "black plastic", UNFOLDED.across, skirt, FORE, sunk=0.030, cell=0.04)
