"""The rounder ute's grille as it is since 2024: one dull black frame with a comb above and a wide opening below, and a glossy bar that joins the lamps. Every
edge was traced from photographs onto the skin. All places are (x, z) as seen from ahead."""
import numpy as np

from badge import badge
from panels import both, box, grown, inside, panel, rounded, sweep, turned
from ute_8_skin import SKIN

FORE, nose = (0, -1, 0), SKIN.nose
BAND = 0.866  # the height at which the frame stands out furthest
FIELD = [(0.352, 1.031), (0.378, 1.028), (0.4225, 0.943), (0.4150, 0.900), (0.404, 0.888)]  # what the comb fills, from above down its side
BADGE = (0, 0.961)


def face(uv):
    """The frame's own face: from the band it falls back upwards to the comb, and downwards to the opening."""
    z, wide = uv[:, 1], np.clip((0.40 - np.abs(uv[:, 0])) / 0.06, 0, 1)
    out = np.interp(z, [0.722, 0.745, BAND - 0.009, BAND + 0.009, 0.895, 1.045], [0.002, 0.006, 0.020, 0.020, 0.004, 0.0])
    return nose()(uv) - np.outer(out * (0.45 + 0.55 * wide), (0, 1, 0))


def cells():
    """The openings of the comb, six-cornered and in columns, each half a cell higher than the next."""
    half = np.array([(-0.0445, 0), (-0.0290, 0.01585), (0.0290, 0.01585), (0.0445, 0), (0.0290, -0.01585), (-0.0290, -0.01585)])
    field = rounded(both(FIELD[1:-1] + [(0.340, 0.870)]), 0.004, 0.02)
    found = []
    for column in range(1, 6):  # the badge hides the first
        for row in range(5):
            x, z = 0.0390 + 0.0734 * column, (0.9975 if column % 2 == 0 else 1.0136) - 0.0318 * row
            cell = half + (x, z)
            cell[:, 0] *= 1 - 0.50 * (1.014 - cell[:, 1])  # towards its foot the whole comb grows narrower
            cell = clipped(cell, field)
            if cell is not None and z > 0.898:
                found.append(rounded(grown(cell, -0.0014), 0.003, 0.01))
    return found


def clipped(cell, field):
    """What of a cell lies within the field; nothing if that is only a splinter."""
    fine = np.concatenate([a + (b - a) * np.linspace(0, 1, 40, endpoint=False)[:, None] for a, b in zip(cell, np.roll(cell, -1, 0))])
    good = inside(fine, field)
    if good.all():
        return cell
    kept = fine[good]
    if len(kept) < 3 or np.ptp(kept[:, 0]) < 0.022 or np.ptp(kept[:, 1]) < 0.020:
        return None
    corners = [c for c in cell if inside(c[None], field)[0]]
    crossings = [fine[i] for i in range(len(fine)) if good[i] != good[i - 1]]
    points = np.array([*corners, *crossings])
    way = points - points.mean(0)
    return points[np.argsort(np.arctan2(way[:, 1], way[:, 0]))]


def frame():
    line = rounded(both([(0.390, 1.0425), (0.4385, 0.9435), (0.4735, 0.889), (0.4825, 0.789), (0.4040, 0.7255)]), [0.006, 0.006, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.006, 0.006], 0.02)
    opening = rounded(both([(0.310, 0.829), (0.397, 0.741), (0.389, 0.734)]), [0.012, 0.008, 0.006, 0.006, 0.008, 0.012], 0.02)
    combs = cells()
    holes = [opening, *combs, *[c[::-1] * (-1, 1) for c in combs]]
    folds = [((-0.40, z), (0.40, z)) for z in (BAND - 0.009, BAND + 0.009, 0.895)] + [((s * 0.34, 0.862), (s * 0.398, 0.745)) for s in (1, -1)]
    panel("grille frame", "black plastic", face, line, FORE, holes, roll=0.0010, deep=0.022, sunk=0.003, cell=0.010, folds=folds)
    panel("behind the grille", "dark", nose(0.075), grown(line, 0.01), FORE, cell=0.05)


def bar():
    """From lamp to lamp, narrow in the middle; beside the lamps it runs down as a broad strip whose inner side, turned to the comb, is black."""
    outer, inner = [(0.545, 0.9490), (0.484, 1.0560)], [(0.436, 1.0445), (0.506, 0.9480)]
    middle = [(x, 1.0530) for x in (0.40, 0.2, -0.2, -0.40)]
    line = rounded([*[(-x, z) for x, z in inner[::-1]], *inner, *outer, *middle, *[(-x, z) for x, z in outer[::-1]]], 0.002, 0.02)
    panel("grille bar", "smoky", nose(), line, FORE, roll=0.0025, deep=0.03, sunk=-0.002, cell=0.014)
    side_ = rounded([(0.391, 1.0435), (0.4395, 0.9455), (0.5045, 0.9475), (0.4345, 1.0435)], 0.0015, 0.02)
    panel("grille bar's side", "gloss black", nose(), side_, FORE, roll=0.001, deep=0.03, sunk=0.003, cell=0.014, mirror=True)
    panel("above the bar", "black plastic", nose(), rounded(both([(0.483, 1.0735), (0.487, 1.055)]), 0.002, 0.02), FORE, sunk=0.022, cell=0.03)


def in_the_opening():
    def across(name, stuff, wide, z, thick, back):
        x = np.linspace(-wide, wide, 40)
        sweep(name, stuff, nose(back)(np.column_stack([x, np.full(40, z)])), [(-0.006, -thick), (0.006, -thick), (0.006, thick), (-0.006, thick)], (0, 0, 1))
    across("grille line", "satin", 0.330, 0.804, 0.0014, 0.012)
    across("grille line", "satin", 0.362, 0.770, 0.0014, 0.012)
    for z in np.arange(0.742, 0.832, 0.0115):  # what cools the engine
        across("cooler", "dark metal", 0.285, z, 0.0026, 0.055)
    for x in (-0.263, -0.1315, 0, 0.1315, 0.263):
        sweep("grille post", "black plastic", nose(0.016)(np.array([(x, 0.732), (x, 0.780), (x, 0.832)])), [(-0.0014, -0.006), (0.0014, -0.006), (0.0014, 0.006), (-0.0014, 0.006)], FORE)
    front = float(nose()(np.array([(0.0, 0.80)]))[0, 1])
    box("camera foot", "black plastic", (-0.055, front + 0.012, 0.780), (0.055, front + 0.05, 0.834), 0.005)
    box("camera", "gloss black", (-0.020, front - 0.004, 0.786), (0.020, front + 0.03, 0.822), 0.005)
    turned("camera eye", "lens", (0, front - 0.002, 0.803), FORE, [(0, 0.010), (0.005, 0.010), (0.006, 0.008), (0.004, 0.006), (0.005, 0.0)], 28)


def grille():
    for build in (frame, bar, in_the_opening):
        build()
    badge(nose(-0.014), BADGE, (0.1062, 0.0733), (0.0889, 0.0582), (0.006, 0.006), rim=(0.0952, 0.0643), bulge=0.016)
