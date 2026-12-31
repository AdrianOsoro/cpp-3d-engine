"""The rounder ute's front bumper as it is since 2024: creased faces, a tall black field with the fog lamp at each corner, and below a black rail that holds a
silver plate. Every corner was measured from two photographs at once, which agreed to within half a centimetre. Places are (u, z) along the skin."""
import numpy as np

from facets import Facets
from panels import both, box, circle, grown, panel, rounded, sweep
from ute_8_lamp import BELOW, INNER, SEAM
from ute_8_skin import GAP, SKIN, with_faces

FORE, MIDDLE = (0, -1, 0), SKIN.ahead
CORNER = [(-0.247, 0.843), (-0.287, 0.862), (-0.335, 0.893), (-0.370, 0.921), (-0.392, 0.942)]  # the seam between wing and bumper, from the arch up to the lamp

# What stands out of the smooth skin, and by how many millimetres -----------------------------------------------------------------------------------------
PAINTED = {
    "ring middle": (MIDDLE - 0.02, 0.700, 12), "ring foot": (-1.143, 0.697, 12), "ring bend": (-1.120, 0.700, 12), "ring side": (-0.997, 0.788, 12), "ring top": (-0.961, 0.918, 8),
    "face middle": (MIDDLE - 0.02, 0.725, -3), "face foot": (-1.121, 0.722, -3), "face side": (-1.026, 0.788, -2), "face bend": (-1.031, 0.887, -4), "face top": (-1.055, 0.945, -3), "face lamp": (-0.969, 0.948, 2),
    "hollow middle": (MIDDLE - 0.02, 0.663, -26), "hollow": (-1.113, 0.658, -26), "hollow end": (-1.045, 0.656, -20),
    "slot middle": (MIDDLE - 0.02, 0.620, -32), "slot": (-1.042, 0.620, -32),
    "tip": (-1.011, 0.694, 41), "tip within": (-1.051, 0.695, 4), "ridge": (-0.863, 0.574, 52), "rail top": (-0.994, 0.581, 22), "rail bend": (-0.905, 0.500, 68), "rail foot": (-0.850, 0.396, 74),
    "low bend": (-0.802, 0.487, 62), "low side": (-0.585, 0.501, 34), "foot": (-0.732, 0.380, 62), "foot side": (-0.500, 0.372, 24), "arch foot": (-0.412, 0.372, 8), "arch": (-0.405, 0.560, 4), "arch high": (-0.360, 0.720, 2),
    "fog inmost": (-0.765, 0.668, -20), "fog foot": (-0.630, 0.581, 10), "fog low": (-0.536, 0.640, 6), "fog side": (-0.537, 0.735, 8), "fog high": (-0.554, 0.878, 6), "fog top": (-0.672, 0.908, 6), "fog bend": (-0.636, 0.786, 22),
    "block foot": (-0.817, 0.787, 17), "block top": (-0.764, 0.902, 8), "flat": (-0.916, 0.725, 0),
    "seam": (-0.420, 0.958, 0), "seam arch": (-0.247, 0.843, 0), "lamp": (-0.600, 0.940, 0), "lamp end": (-0.957, 0.955, 0), "beyond": (MIDDLE - 0.02, 1.0, -3), "below": (MIDDLE - 0.02, 0.36, -32)}
EDGES = [("ring middle", "ring foot", "ring bend", "ring side", "ring top"), ("face middle", "face foot", "face side", "face bend", "face top"), ("fog inmost", "tip", "ridge", "fog foot"), ("tip", "tip within"),
         ("ridge", "rail bend"), ("low side", "low bend", "rail bend"), ("fog bend", "block foot", "ring side"), ("fog top", "block top", "ring top"), ("rail top", "rail bend", "rail foot"), ("hollow middle", "hollow", "hollow end")]
LOWER = {
    "top middle": (MIDDLE - 0.02, 0.610, 36), "top": (-1.045, 0.606, 36), "lip middle": (MIDDLE - 0.02, 0.584, 70), "lip": (-1.060, 0.582, 70), "end": (-1.000, 0.584, 42), "bend": (-0.905, 0.502, 72), "foot": (-0.845, 0.390, 77),
    "plate middle": (MIDDLE - 0.02, 0.552, 56), "plate": (-1.120, 0.545, 54), "plate side": (-1.043, 0.471, 34), "plate foot": (-0.970, 0.390, 2), "foot middle": (MIDDLE - 0.02, 0.400, 2),
    "over middle": (MIDDLE - 0.02, 0.650, 36), "over": (-0.980, 0.650, 36), "beyond": (-0.840, 0.530, 60), "beyond foot": (-0.780, 0.350, 77), "under": (-0.970, 0.350, -6), "under middle": (MIDDLE - 0.02, 0.350, -6)}  # around the rail, so that nothing breaks off at its edge
LOWER_EDGES = [("top middle", "top", "end"), ("lip middle", "lip", "bend"), ("plate middle", "plate", "plate side", "plate foot")]

FOG = [(-0.577, 0.908), (-0.545, 0.877), (-0.520, 0.734), (-0.523, 0.645), (-0.560, 0.608), (-0.612, 0.580), (-0.700, 0.586), (-0.722, 0.594), (-0.787, 0.662), (-0.787, 0.680), (-0.604, 0.787), (-0.630, 0.884), (-0.660, 0.908)]
PAINT, RAIL = Facets(PAINTED, EDGES, 0.005, gives=0.005), Facets(LOWER, LOWER_EDGES, 0.004)
painted, rail = with_faces(PAINT).across, with_faces(RAIL).across


def ahead(points):  # from (u, z) to what across() takes
    return [(u - MIDDLE, z) for u, z in points]


def whole(half):  # an outline from its half, given from the middle outwards
    return both(ahead(half))


def on_both_sides(folds):
    pairs = [ahead(fold) for fold in folds]
    return pairs + [[(-u, z) for u, z in pair] for pair in pairs]


def shell(arch):
    """The painted part; `arch` is its edge over the wheel, from the corner down."""
    fog = rounded(ahead(FOG), [0.02, 0.03, 0.05, 0.03, 0.03, 0.03, 0.02, 0.02, 0.012, 0.012, 0.02, 0.03, 0.012], 0.015)
    above = [(MIDDLE, 0.7245), (-1.123, 0.7225), (-1.027, 0.788), (-1.032, 0.888), (-1.057, 0.945), (-0.968, 0.947), (INNER[1], 0.932), *BELOW[::-1], SEAM, *CORNER[::-1], *arch]
    below = [(-0.500, 0.380), (-0.732, 0.391), (-0.850, 0.398), (-0.907, 0.498), (-0.996, 0.578), (-1.038, 0.607), (-1.052, 0.632), (MIDDLE, 0.638)]
    half = ahead([*above[1:], *below[:-1]])
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]]], 0.005, 0.02)
    panel("bumper", "paint", painted, grown(line, -GAP), FORE, [fog, fog[::-1] * (-1, 1)], cell=0.013, deep=0.03, folds=on_both_sides(PAINT.folds()))
    eye = circle((-0.788 - MIDDLE, 0.728), 0.0105, 28)
    panel("parking eye gap", "dark", painted, grown(eye, 0.0015), FORE, sunk=-0.0003, deep=0.001, roll=0.0002, mirror=True)
    panel("parking eye", "paint", painted, eye, FORE, sunk=-0.0015, deep=0.003, roll=0.0015, mirror=True)
    return fog


def fog_field(fog):
    lamp = rounded(ahead([(-0.622, 0.690), (-0.690, 0.688), (-0.716, 0.664), (-0.696, 0.630), (-0.672, 0.612), (-0.632, 0.616), (-0.612, 0.636)]), 0.010, 0.012)
    panel("fog field", "gloss black", painted, grown(fog, -0.0015), FORE, [lamp], roll=0.004, deep=0.03, sunk=0.004, cell=0.013, mirror=True, folds=[ahead([(-0.575, 0.890), (-0.562, 0.735)]), ahead([(-0.562, 0.735), (-0.566, 0.640)])])
    panel("fog frame", "satin", painted, grown(lamp, 0.0028), FORE, [grown(lamp, 0.0004)], roll=0.0008, deep=0.004, sunk=0.0025, cell=0.02, mirror=True)
    panel("fog hollow", "gloss black", painted, grown(lamp, 0.004), FORE, sunk=0.030, cell=0.03, mirror=True)
    glass = rounded(ahead([(-0.624, 0.679), (-0.677, 0.679), (-0.677, 0.636), (-0.624, 0.636)]), 0.017, 0.008)
    panel("fog lamp ring", "chrome", painted, glass, FORE, [grown(glass, -0.004)], roll=0.001, deep=0.02, sunk=0.012, cell=0.02, mirror=True)
    panel("fog lamp", "lamp bowl", painted, grown(glass, -0.004), FORE, roll=0.004, deep=0.01, sunk=0.018, cell=0.01, mirror=True)
    panel("fog lamp light", "lens", painted, rounded(ahead([(-0.640, 0.668), (-0.661, 0.668), (-0.661, 0.647), (-0.640, 0.647)]), 0.004), FORE, roll=0.002, deep=0.01, sunk=0.013, cell=0.01, mirror=True)
    panel("fog lamp cover", "clear", painted, grown(glass, -0.002), FORE, roll=0.003, deep=0.004, sunk=0.009, cell=0.02, mirror=True)
    for u, z in ((-0.628, 0.762), (-0.628, 0.738), (-0.628, 0.714), (-0.661, 0.724), (-0.661, 0.700)):  # a hint of the grille's combs above it
        comb = rounded(ahead([(u + 0.014, z), (u + 0.007, z - 0.010), (u - 0.009, z - 0.010), (u - 0.016, z), (u - 0.009, z + 0.010), (u + 0.007, z + 0.010)]), 0.002, 0.01)
        panel("fog comb", "satin", painted, comb, FORE, [grown(comb, -0.0016)], roll=0.0006, deep=0.003, sunk=0.0028, cell=0.02, mirror=True)
        panel("fog comb within", "dark", painted, grown(comb, -0.0014), FORE, roll=0.0003, deep=0.001, sunk=0.0036, cell=0.02, mirror=True)
    ridge = ahead([(-0.592, 0.660), (-0.596, 0.622), (-0.628, 0.597), (-0.700, 0.602)])
    sweep("fog frame below", "satin", painted(np.array(rounded_line(ridge))) + (0, 0.0025, 0), [(-0.0014, -0.002), (0.0014, -0.002), (0.0014, 0.0016), (-0.0014, 0.0016)], FORE, mirror=True)


def rounded_line(line, times=2):  # its corners cut, its ends kept
    for _ in range(times):
        line = [line[0], *[tuple(np.add(np.multiply(a, 1 - t), np.multiply(b, t))) for a, b in zip(line, line[1:]) for t in (0.25, 0.75)], line[-1]]
    return line


def in_the_slot():
    panel("behind the slot", "dark", painted, rounded(whole([(-1.100, 0.655), (-1.020, 0.630), (-1.010, 0.560)]), 0.01), FORE, sunk=0.045, cell=0.05)
    for z in (0.627, 0.618):
        x = np.linspace(-0.44, 0.44, 40)
        sweep("slot bar", "black plastic", SKIN.nose(0.058)(np.column_stack([x, np.full(40, z)])), [(-0.007, -0.0015), (0.007, -0.0015), (0.007, 0.0015), (-0.007, 0.0015)], (0, 0, 1))


def rail_and_plate():
    line = rounded(whole([(-1.045, 0.606), (-0.999, 0.583), (-0.9075, 0.502), (-0.852, 0.400), (-0.975, 0.396)]), [0.01, 0.02, 0.03, 0.006, 0.02, 0.02, 0.006, 0.03, 0.02, 0.01], 0.02)
    panel("bumper rail", "black plastic", rail, line, FORE, roll=0.005, deep=0.04, cell=0.013, folds=on_both_sides(RAIL.folds()))
    steps = [(-0.100, 0.100), (0.203, 0.366), (-0.366, -0.203)]  # broad ribs, by the way from the middle

    def ribbed(uv):
        a, z = uv[:, 0], uv[:, 1]
        up = np.clip((0.538 - z) / 0.016, 0, 1) * np.clip((z - 0.392) / 0.050, 0, 1)
        on = sum(np.clip((a - low) / 0.016, 0, 1) * np.clip((high - a) / 0.016, 0, 1) for low, high in steps)
        return rail(uv) - np.outer(0.019 * on * up, (0, 1, 0))

    shape = rounded(whole([(-1.134, 0.548), (-1.116, 0.543), (-1.075, 0.507), (-1.043, 0.471), (-0.990, 0.403)]), [0.01, 0.02, 0.03, 0.03, 0.006, 0.006, 0.03, 0.03, 0.02, 0.01], 0.02)
    beside = [((a, 0.415), (a, 0.534)) for low, high in steps for a in (low, low + 0.016, high - 0.016, high)]
    across = [((low, z), (high, z)) for low, high in steps for z in (0.442, 0.522, 0.538)]
    panel("silver plate", "bumper silver", ribbed, shape, FORE, roll=0.004, deep=0.016, sunk=-0.006, cell=0.007, folds=beside + across)
    skirt = rounded(whole([(-1.200, 0.440), (-1.090, 0.430), (-0.960, 0.412), (-0.720, 0.400), (-0.690, 0.384), (-0.740, 0.364), (-0.930, 0.370), (-1.090, 0.385), (-1.200, 0.395)]), 0.012)
    panel("skirt", "black plastic", SKIN.across, skirt, FORE, sunk=0.030, cell=0.04)


def number_plate():
    front = -1.040  # before the rail, whose lip it hangs over
    box("number plate", "plate", (-0.186, front - 0.006, 0.539), (0.186, front, 0.673), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.001, 0.537), (0.190, front + 0.007, 0.678), 0.004)
    box("plate holder", "black plastic", (-0.150, front + 0.004, 0.600), (0.150, front + 0.130, 0.640), 0.004)


def bumper(arch):
    fog_field(shell(arch))
    in_the_slot()
    rail_and_plate()
    number_plate()
