"""The front of the rounder ute's successor: wings with their black flares, and the bonnet. Bumper, grille and lamps have files of their own."""
import numpy as np

from cab import LEFT, wheel_house
from panels import grown, loft, panel, rounded, smooth
from ute_8_nose import DOOR
from ute_8_skin import GAP, screen
from ute_9_bumper import CORNER, PAINT, bumper, wing
from ute_9_grille import grille
from ute_9_lamp import REAR, lamps
from ute_9_flare import even, flare
from ute_9_skin import EDGE, WING_TOP, bonnet, bonnet_folds, side, with_faces

# The flare over the wheel, (y, z) from its hind foot over the top to its fore one: its outer edge, the crease along it, and the edge of the opening.
OUTER = [(0.480, 0.500), (0.482, 0.539), (0.476, 0.631), (0.460, 0.723), (0.435, 0.778), (0.350, 0.905), (0.258, 0.983), (0.197, 1.010), (0.078, 1.018), (-0.041, 1.016), (-0.159, 1.007), (-0.247, 0.993), (-0.291, 0.980), (-0.334, 0.946), (-0.415, 0.825), (-0.478, 0.725), (-0.511, 0.660), (-0.525, 0.590), (-0.530, 0.500)]
INNER = [(0.402, 0.480), (0.399, 0.510), (0.387, 0.633), (0.371, 0.687), (0.324, 0.748), (0.232, 0.853), (0.171, 0.897), (0.112, 0.914), (0.023, 0.915), (-0.095, 0.910), (-0.183, 0.893), (-0.232, 0.865), (-0.298, 0.797), (-0.369, 0.706), (-0.411, 0.636), (-0.430, 0.531), (-0.432, 0.480)]


OUT, IN = even(OUTER), even(INNER)
SPLIT = int(np.argmin(np.hypot(*(OUT - CORNER[0]).T)))  # where the seam between wing and bumper meets the flare


def wings():
    upper = [(u, float(WING_TOP(u))) for u in np.linspace(0.245, -0.365, 34)]
    over = OUT[:SPLIT + 1] + (IN - OUT)[:SPLIT + 1] * 0.25  # it ends behind the flare
    line = rounded([*DOOR, (0.479, 1.345), (0.474, 1.392), (0.400, 1.392), (0.300, 1.388), *upper, *REAR, *CORNER[::-1], *over[::-1]], [0.02, 0.05, *[0.4] * 6, 0.004, 0.02, 0.1, 0.02, 0.02, *[0.4] * 32, 0.006, *[0.1] * len(REAR), *[0.1] * (len(CORNER) - 1), 0.004, 0.004, *[0.4] * SPLIT], 0.03)
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, deep=0.05, cell=0.016, mirror=True)
    wheel_house(side, IN, (-0.02, 0.42))


def hood():
    half = EDGE[:, :2]
    back = [(x, 0.178 + 0.067 * (x / 0.754) ** 2) for x in np.linspace(0, 0.754, 16)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2:0:-1]], *[(-x, y) for x, y in back[:0:-1]]])
    panel("bonnet", "paint", bonnet, grown(rounded(line, 0.012, 0.02), -GAP), (0, -0.2, 1), deep=0.035, cell=0.018, folds=bonnet_folds())


def corner_pieces():
    """The black piece on either side that fills the corner between bonnet, wing and glass."""
    x = np.linspace(0.40, 0.757, 14)
    fore = bonnet(np.column_stack([x, 0.178 + 0.067 * (x / 0.754) ** 2 + GAP])) - (0, 0, 0.004)
    hind = screen(np.column_stack([np.minimum(x, 0.752), np.full(14, 0.020)])) - (0, 0.004, 0)
    loft("screen corner", "black plastic", fore, hind, 0.002, (0, -0.3, 1), across=4)


def front():
    wings()
    paint = np.concatenate([wing(OUT[:SPLIT + 1]), with_faces(PAINT).side(OUT[SPLIT + 1:])]) - side(OUT)
    flare(side, OUT, IN, (0, 0, 0.45), paint[:, 0], SPLIT)
    hood()
    corner_pieces()
    bumper()
    grille()
    lamps()
