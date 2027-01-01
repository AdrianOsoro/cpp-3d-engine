"""The front of the rounder ute: wings and bonnet. The bumper, the grille and the lamps have files of their own."""
import numpy as np

from cab import LEFT, wheel_house
from panels import grown, panel, rounded, smooth
from ute_8_bumper import CORNER, bumper
from ute_8_grille import grille
from ute_8_lamp import REAR, lamps
from ute_8_skin import EDGE, GAP, WING_TOP, bonnet, side, wing

ARCH = [(0.420, 0.50), (0.405, 0.56), (0.345, 0.71), (0.240, 0.862), (0.130, 0.893), (0.0, 0.900), (-0.120, 0.890), (-0.206, 0.866), (-0.250, 0.843), (-0.286, 0.812), (-0.323, 0.757), (-0.347, 0.715), (-0.370, 0.665), (-0.395, 0.560), (-0.410, 0.460), (-0.415, 0.395)]
ROUND = smooth(ARCH)  # over the wheel
OVER_WING = [p for p in ROUND if p[0] > CORNER[0][0] + 0.008]
IN_BUMPER = [p for p in ROUND if p[0] < CORNER[0][0] - 0.008]
DOOR = [(0.527, 0.523), (0.500, 0.560), (0.467, 0.662), (0.438, 0.846), (0.424, 1.030), (0.425, 1.152), (0.433, 1.225), (0.450, 1.275)]  # the front door's fore edge


def wings():
    upper = [(u, float(WING_TOP(u))) for u in np.linspace(0.287, -0.284, 28)]
    line = rounded([*DOOR, (0.479, 1.345), (0.474, 1.392), (0.400, 1.392), (0.330, 1.3915), *upper, *REAR, *CORNER[::-1], *OVER_WING[::-1]], [0.02, 0.05, *[0.4] * 6, 0.004, 0.02, 0.1, 0.02, 0.02, *[0.4] * 26, 0.006, 0.03, 0.1, 0.1, 0.1, 0.006, 0.1, 0.1, 0.1, 0.1, 0.006, *[0.0] * (len(OVER_WING) - 1), 0.02])
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, deep=0.05, cell=0.016, mirror=True)
    wheel_house(side, ROUND, (-0.02, 0.42))


def hood():
    half = EDGE[:, :2]
    back = [(x, 0.178 + 0.109 * (x / 0.741) ** 2.4) for x in np.linspace(0, 0.741, 16)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2:0:-1]], *[(-x, y) for x, y in back[:0:-1]]])
    panel("bonnet", "paint", bonnet, grown(rounded(line, 0.012, 0.02), -GAP), (0, -0.2, 1), deep=0.035, cell=0.018)


def front():
    wings()
    hood()
    bumper(IN_BUMPER)
    grille()
    lamps()
