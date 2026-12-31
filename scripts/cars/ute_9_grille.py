"""Between the lamps of the rounder ute's successor: a glossy black bar for the maker's name, and under it a painted honeycomb. Places are (x, z) from ahead."""
import numpy as np

from panels import both, box, grown, inside, panel, rounded, sweep, turned
from ute_8_skin import GAP
from ute_9_bumper import PAINTED, painted
from ute_9_skin import BAR_TOP, SKIN, from_ahead

FORE, nose = (0, -1, 0), SKIN.nose
WIDE, HIGH, BROW = 0.1080, 0.0268, 0.0083  # of a cell from post to post, from row to row, and half a post
SEAM = [(0.541, 1.044), (0.524, 0.857)]  # between this and the bumper
FIELD = [(0.515, 1.018), (0.498, 0.868)]  # what the honeycomb fills


bar_face = from_ahead(SKIN.across, 1.08)


def face(xz):
    """The bumper's own creased skin. The seam beside it, given by its two ends, is met exactly; between the seams all keeps its share of the width."""
    ends = [PAINTED[n] for n in ("grille foot", "grille top")]
    high = np.array([end[1] for end in ends])
    share = np.interp(xz[:, 1], high, [end[0] - SKIN.ahead for end in ends]) / np.interp(xz[:, 1], high, [x for x, _ in SEAM[::-1]])
    return painted(np.column_stack([xz[:, 0] * share, xz[:, 1]]))


def bar():
    line = rounded(both([(0.4895, BAR_TOP - 0.004), (0.4930, 1.047), (0.4700, 1.0425)]), [0.003, 0.003, 0.02, 0.02, 0.003, 0.003], 0.02)
    panel("name bar", "gloss black", bar_face, line, FORE, roll=0.003, deep=0.03, sunk=0.004, cell=0.014)
    x = np.linspace(-0.462, 0.462, 40)
    sweep("name bar lip", "dark glass", bar_face(np.column_stack([x, np.full(40, 1.1155)])) - (0, 0.001, 0), [(-0.004, -0.002), (0.004, -0.002), (0.004, 0.002), (-0.004, 0.002)], (0, 0, 1))


def cells():
    field = rounded(both(FIELD), 0.004, 0.02)
    hexagon = np.array([(WIDE / 2 - 0.0072, -BROW), (WIDE / 2 - 0.0072, BROW), (0, HIGH - BROW - 0.0024), (-WIDE / 2 + 0.0072, BROW), (-WIDE / 2 + 0.0072, -BROW), (0, -HIGH + BROW + 0.0024)])
    found = []
    for row in range(7):
        for column in range(-6, 7):
            cell = hexagon + (WIDE * (column + 0.5 * (row % 2)), 1.0230 - HIGH * row)
            cell = within(cell, field)
            if cell is not None:
                found.append(rounded(cell, 0.0015, 0.01))
    return found


def within(cell, field):
    """What of a cell lies within the field; nothing if that is only a splinter."""
    fine = np.concatenate([a + (b - a) * np.linspace(0, 1, 60, endpoint=False)[:, None] for a, b in zip(cell, np.roll(cell, -1, 0))])
    good = inside(fine, field)
    if good.all():
        return cell
    kept = fine[good]
    if len(kept) < 3 or np.ptp(kept[:, 0]) < 0.020 or np.ptp(kept[:, 1]) < 0.008:
        return None
    points = np.array([*[c for c in cell if inside(c[None], field)[0]], *[fine[i] for i in range(len(fine)) if good[i] != good[i - 1]]])
    way = points - points.mean(0)
    return points[np.argsort(np.arctan2(way[:, 1], way[:, 0]))]


def honeycomb():
    line = rounded(both(SEAM), 0.004, 0.02)
    panel("grille", "paint", face, grown(line, -GAP), FORE, cells(), roll=0.0014, deep=0.026, cell=0.012)
    panel("behind the grille", "dark", nose(0.085), grown(line, 0.005), FORE, cell=0.05)
    for z in np.arange(0.880, 1.010, 0.0125):  # what cools the engine
        x = np.linspace(-0.40, 0.40, 30)
        sweep("cooler", "dark metal", nose(0.070)(np.column_stack([x, np.full(30, z)])), [(-0.006, -0.0026), (0.006, -0.0026), (0.006, 0.0026), (-0.006, 0.0026)], (0, 0, 1))
    front = float(face(np.array([(0.0, 0.996)]))[0, 1])
    box("camera", "gloss black", (-0.014, front - 0.004, 0.983), (0.014, front + 0.03, 1.009), 0.005)
    turned("camera eye", "lens", (0, front - 0.003, 0.996), FORE, [(0, 0.009), (0.004, 0.009), (0.005, 0.007), (0.003, 0.005), (0.004, 0.0)], 28)


def grille():
    bar()
    honeycomb()
