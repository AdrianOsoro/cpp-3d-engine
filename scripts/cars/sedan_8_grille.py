"""The sedan's lower grille: five bars to each side that run out to a point, the bright brackets around them, the fog lamps in their windows.
Every edge was traced from a photograph onto the skin; all places are (u, v) on it."""
import numpy as np

from panels import box, grown, panel, rounded, smooth, sweep, turned
from sedan_8_skin import AHEAD, ahead, nose, whole

FORE = (0, -1, 0)
BRACKET = smooth([(-0.997, 0.567), (-0.941, 0.569), (-0.880, 0.570), (-0.851, 0.568), (-0.821, 0.562), (-0.792, 0.550), (-0.764, 0.527), (-0.736, 0.495), (-0.708, 0.459), (-0.649, 0.390), (-0.620, 0.356), (-0.597, 0.325), (-0.587, 0.306), (-0.586, 0.290), (-0.592, 0.278), (-0.606, 0.268), (-0.637, 0.258), (-0.682, 0.252), (-0.741, 0.248), (-0.799, 0.247), (-0.920, 0.247), (-1.044, 0.246)], 2)  # its outer line, from the upper tip
WITHIN = smooth([(-1.010, 0.262), (-0.921, 0.265), (-0.829, 0.267), (-0.770, 0.267), (-0.711, 0.270), (-0.666, 0.276), (-0.645, 0.284), (-0.636, 0.297), (-0.634, 0.310), (-0.638, 0.324), (-0.650, 0.342), (-0.679, 0.379), (-0.708, 0.415), (-0.737, 0.453), (-0.765, 0.488), (-0.793, 0.519), (-0.822, 0.539), (-0.851, 0.550), (-0.895, 0.555), (-0.941, 0.557), (-0.990, 0.557)], 2)  # and its inner one, back again
POINT = [(-0.985, 0.5525), (-0.919, 0.5505), (-0.880, 0.542), (-0.851, 0.531), (-0.835, 0.521)]  # the bumper's point below the bracket's tip
MOUTH = [(-0.912, 0.516), (-1.024, 0.506), (-1.085, 0.501), (-1.103, 0.504), (-1.120, 0.518), (-1.150, 0.538), (-1.184, 0.554), (-1.225, 0.562), (-1.311, 0.565), (AHEAD, 0.569)]  # the grille's upper edge
SKIRT = [(-1.095, 0.2115), (-1.200, 0.204), (-1.350, 0.198), (AHEAD, 0.196)]
SHELF = [(AHEAD, 0.286), (-1.300, 0.289), (-1.091, 0.284), (-1.010, 0.268)]
SLATS = [  # each bar's outline, and the bright line below it
    ([(-1.085, 0.489), (-1.083, 0.469), (-0.823, 0.4885), (-0.800, 0.4925), (-0.913, 0.4975)], [(-1.080, 0.462), (-0.945, 0.4745), (-0.787, 0.486)]),
    ([(-1.062, 0.449), (-1.064, 0.429), (-0.810, 0.448), (-0.760, 0.4525), (-0.884, 0.456)], [(-1.058, 0.422), (-0.916, 0.4365), (-0.750, 0.448)]),
    ([(-1.043, 0.407), (-1.045, 0.387), (-0.827, 0.406), (-0.726, 0.4135), (-0.856, 0.417)], [(-1.043, 0.380), (-0.872, 0.398), (-0.719, 0.408)]),
    ([(-1.025, 0.368), (-1.028, 0.348), (-0.798, 0.367), (-0.699, 0.3735), (-0.828, 0.377)], [(-1.023, 0.341), (-0.844, 0.359), (-0.690, 0.369)]),
    ([(-1.005, 0.328), (-1.006, 0.309), (-0.905, 0.3165), (-0.903, 0.3325)], [(-1.002, 0.303), (-0.950, 0.3075), (-0.903, 0.312)]),
]
WINDOW = [(-0.892, 0.319), (-0.880, 0.327), (-0.756, 0.329), (-0.737, 0.320), (-0.723, 0.309), (-0.724, 0.298), (-0.747, 0.286), (-0.773, 0.283), (-0.860, 0.283), (-0.872, 0.290)]  # before the fog lamp


def brackets():
    line = rounded(ahead([*BRACKET, *WITHIN]), [0.002, *[0.0] * (len(BRACKET) - 2), 0.004, 0.004, *[0.0] * (len(WITHIN) - 2), 0.002], 0.012)
    panel("bracket", "satin", nose(), grown(line, -0.0015), FORE, roll=0.003, deep=0.03, sunk=0.004, cell=0.012, mirror=True)


def bars():
    for slat, line in SLATS:
        panel("grille slat", "slate", nose(), rounded(ahead(slat), 0.001, 0.02), FORE, roll=0.001, deep=0.006, sunk=0.016, cell=0.03, mirror=True)
        below = [(u, v - half) for (u, v), half in zip(line, (0.003, 0.0025, 0.001))]
        above = [(u, v + half) for (u, v), half in zip(line, (0.003, 0.0025, 0.001))]
        panel("slat edge", "satin", nose(), rounded(ahead([*below, *above[::-1]]), [0.0, 0.3, 0.0, 0.0, 0.3, 0.0], 0.02), FORE, roll=0.0006, deep=0.004, sunk=0.012, cell=0.03, mirror=True)
        begins, low = line[0][0], slat[1][1]
        across = np.linspace(-(begins - AHEAD), begins - AHEAD, 40)
        for v, half, back in ((low - 0.007, 0.004, 0.016), (low + 0.0185, 0.002, 0.022)):  # in the middle they go on as thin black ones
            sweep("grille bar", "black plastic", nose(back)(np.column_stack([across, np.full(40, v)])), [(-0.016, -half), (0.016, -half), (0.016, half), (-0.016, half)], (0, 0, 1))
    for a in np.arange(-0.42, 0.421, 0.07):
        sweep("grille rib", "black plastic", nose(0.036)(np.array([(a, 0.292), (a, 0.40), (a, 0.555)])), [(-0.002, -0.006), (0.002, -0.006), (0.002, 0.006), (-0.002, 0.006)], (0, -1, 0))


def fog_lamps():
    window = rounded(ahead(WINDOW), [0.004, 0.01, 0.02, 0.05, 0.01, 0.01, 0.02, 0.05, 0.006, 0.006], 0.01)
    panel("fog lamp frame", "gloss black", nose(), grown(window, 0.007), FORE, [window], roll=0.002, deep=0.05, sunk=0.008, cell=0.02, mirror=True)
    ledge = [(-1.006, 0.268), (-0.921, 0.2705), (-0.829, 0.271), (-0.770, 0.271), (-0.711, 0.274), (-0.668, 0.280), (-0.650, 0.287), (-0.641, 0.298), (-0.640, 0.310), (-0.652, 0.320), (-0.713, 0.317), (-0.713, 0.297), (-0.744, 0.2785), (-0.866, 0.2765), (-0.898, 0.304), (-1.003, 0.296)]
    panel("fog lamp shelf", "gloss black", nose(), rounded(ahead(ledge), [0.002, 0.2, 0.2, 0.2, 0.1, 0.03, 0.01, 0.01, 0.01, 0.006, 0.002, 0.01, 0.02, 0.01, 0.01, 0.002], 0.015), FORE, roll=0.001, sunk=0.018, deep=0.04, cell=0.02, mirror=True)
    for s in (1, -1):
        at = nose()(np.array([(s * (-0.783 - AHEAD), 0.306)]))[0]
        way = np.array([s * 0.35, -0.93, 0])
        turned("fog lamp", "chrome", at - way * 0.034, way, [(-0.02, 0.021), (0.006, 0.021), (0.008, 0.019), (0.002, 0.015), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.032, way, [(0.006, 0.019), (0.010, 0.012), (0.012, 0.0)], 32)


def wide_grille():
    skirt = [*SHELF, (-1.034, 0.247), (-1.058, 0.231), *SKIRT]
    panel("skirt", "black plastic", nose(), rounded(whole(skirt), 0.004, 0.02), FORE, sunk=0.006, deep=0.05, cell=0.02)
    beside = [p for p in WITHIN[::-1] if p[0] > -0.870 or p[1] < 0.4]
    hole = grown(rounded(whole([*MOUTH[::-1], *POINT[:1:-1], *beside, *SHELF[::-1][1:]]), 0.004, 0.02), 0.004)
    panel("behind the grille", "dark", nose(), hole, FORE, sunk=0.075, deep=0.08, cell=0.05)
    brackets()
    bars()
    fog_lamps()
    front = float(nose()(np.array([(0.0, 0.40)]))[0, 1])
    box("number plate", "plate", (-0.186, front - 0.016, 0.352), (0.186, front - 0.010, 0.486), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.011, 0.348), (0.190, front + 0.03, 0.490), 0.004)
