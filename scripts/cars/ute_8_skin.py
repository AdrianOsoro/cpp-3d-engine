"""The skin of a rounder ute, the eighth of its line, see round_skin.py. Its measures were read off photographs whose cameras were worked out from the wheels,
to about 2 cm."""
import numpy as np

from nets import tied
from round_skin import RoundSkin, Roof, Screen, smooth
from s70_skin import table

GAP = 0.0026  # each panel ends this far before the line between two
AXLES, TYRE, WIDE, RIM = 3.085, 0.388, 0.262, 0.2385
HALF = 0.905  # of the width, without the swelling over the wheels
NOSE, TAIL = -0.960, 4.170

# The line round the car, and how far the skin lies within it by height -----------------------------------------------------------------------------------
LINE = [(0, NOSE), (0.20, -0.948), (0.40, -0.900), (0.50, -0.855), (0.61, -0.774), (0.70, -0.697), (0.785, -0.610), (0.842, -0.52), (0.876, -0.42), (0.896, -0.32), (HALF, -0.20), (HALF, 3.60), (0.898, 3.95), (0.882, 4.06), (0.835, 4.135), (0.75, 4.155), (0.40, 4.167), (0, TAIL)]
SIDE = table([(0.42, 0.055), (0.50, 0.034), (0.56, 0.020), (0.70, 0.008), (0.85, 0.0), (1.00, 0.004), (1.14, 0.014), (1.22, 0.030), (1.275, 0.052), (1.31, 0.077), (1.50, 0.146), (1.70, 0.234), (1.78, 0.275)], 0.018)
FRONT = table([(0.40, 0.13), (0.46, 0.075), (0.50, 0.050), (0.575, 0.012), (0.62, 0.0), (0.88, 0.0), (0.925, 0.012), (0.955, 0.050), (0.99, 0.064), (1.08, 0.080), (1.16, 0.095), (1.30, 0.13)], 0.010)
UPRIGHT = table([(0.40, 0.13), (0.46, 0.075), (0.50, 0.050), (0.575, 0.012), (0.62, 0.0), (0.88, 0.0), (0.93, 0.004), (1.00, 0.013), (1.07, 0.022), (1.16, 0.050), (1.30, 0.13)], 0.010)  # between the lamps: the grille leans back by only seven degrees
REAR = table([(0.40, 0.03), (0.80, 0.010), (0.90, 0.0), (1.20, 0.0), (1.33, 0.014)], 0.02)
SHOULDER = table([(-0.54, 1.42), (-0.41, 1.30), (-0.30, 1.19), (-0.24, 1.170), (-0.16, 1.176), (-0.10, 1.186), (0.05, 1.220), (0.15, 1.254), (0.245, 1.298), (0.35, 1.338), (0.48, 1.364), (0.60, 1.376)], 0.02)  # height of the wing where it has rolled over


# The bulge over a front wheel, by how far one is from the wheel's middle: close to the arch the wing stands out, and beyond a round edge it leans in quickly, so that
# the lamp's outer edge leans too. From the outline seen from ahead; the lamp's edge, measured apart, lies on it to within six millimetres.
BULGE = table([(0.40, 0.022), (0.48, 0.024), (0.540, 0.031), (0.580, 0.034), (0.615, 0.032), (0.645, 0.026), (0.670, 0.011), (0.700, -0.012), (0.734, -0.034), (0.79, -0.045), (0.90, -0.047)], 0.008)

LAMP_ENDS = table([(0.86, -0.55), (0.92, -0.50), (0.958, -0.420), (0.999, -0.373), (1.042, -0.333), (1.087, -0.297), (1.115, -0.284), (1.30, -0.284)], 0.008)  # the u of its outer edge

def swell(u, v):  # over the wheels, and where the grille stands more upright than the lamps beside it
    fore, hind = np.hypot(u + 0.02, v - 0.42), np.hypot(u - AXLES, v - 0.42)
    ends = np.hypot(np.maximum(u, LAMP_ENDS(v)) + 0.02, v - 0.42)  # the glass of the lamp goes on as it is at its edge
    plain = 0.022 * smooth((0.68 - np.minimum(fore, hind)) / 0.15)
    begins, over = np.interp(v, (0.85, 0.96, 1.15), (-0.52, -0.66, -0.80)), np.interp(v, (0.96, 1.15), (0.22, 0.52))  # along the lamp it fades in softly
    more = BULGE(ends) - plain
    more = more * smooth((u - begins) / over) * np.where(more > 0, smooth((0.50 - u) / 0.15), smooth((0.30 - u) / 0.28))  # and ends before the door
    return plain + more + (FRONT(v) - UPRIGHT(v)) * smooth((GRILLE_ENDS - u) / 0.24)


def with_faces(faces):
    """The same skin with creased faces on it, see facets.py."""
    return RoundSkin(LINE, (SIDE, FRONT, REAR), BENDS, lambda u, v: swell(u, v) + faces(u, v), SHOULDER, roll=0.09, even=True)


GRILLE_ENDS = -1.02  # the u beside the lamps, 0.49 m from the middle of the nose
BENDS = (-0.10, 0.42), (3.92, 0.22)
SKIN = RoundSkin(LINE, (SIDE, FRONT, REAR), BENDS, swell, SHOULDER, roll=0.09, even=True)
side, wing, nose, tail, u_at, u_behind = SKIN.side, SKIN.wing, SKIN.nose, SKIN.tail, SKIN.u_at, SKIN.u_behind
screen = Screen((0.262, 1.275), (0.962, 1.742), (0.762, 0.638), bow=(0.098, -0.010), rise=(0.042, -0.032))  # its middle from its outline seen from the side, its edge from two photographs
roof = Roof(table([(0.80, 1.690), (0.90, 1.728), (0.96, 1.749), (1.02, 1.768), (1.10, 1.785), (1.20, 1.801), (1.36, 1.818), (1.55, 1.828), (1.75, 1.839), (2.02, 1.848), (2.20, 1.851), (2.36, 1.847), (2.46, 1.836), (2.50, 1.818), (2.53, 1.795)], 0.03), 0.560, 0.075, belly=0.026)


# The bonnet, which has to meet the wings, the lamps and the grille ---------------------------------------------------------------------------
WING_TOP = table([(-1.06, 1.060), (-1.0, 1.068), (-0.87, 1.087), (-0.73, 1.103), (-0.59, 1.120), (-0.48, 1.131), (-0.38, 1.143), (-0.295, 1.153), (-0.24, 1.170), (-0.17, 1.198), (-0.10, 1.2255), (0.05, 1.271), (0.15, 1.320), (0.245, 1.385)], 0.012)  # v of the line between bonnet and wing, and of the lamps' upper edge
STRIP = [(0.0, 1.070), (0.200, 1.069), (0.360, 1.068), (0.420, 1.0667), (0.455, 1.0652), (0.474, 1.0642)]  # the bonnet's edge above the grille, (x, z)
MIDDLE = table([(-0.945, 1.078), (-0.92, 1.100), (-0.87, 1.124), (-0.80, 1.148), (-0.58, 1.206), (-0.34, 1.243), (0.0, 1.276), (0.30, 1.300)], 0.05)


def bonnet_edge():
    """From the foot of the windscreen along wing, lamp and grille to the middle of the nose: places on the skin."""
    u = np.concatenate([np.linspace(0.245, -0.25, 32), np.linspace(-0.27, float(u_at(0.482)), 32)])
    x = np.linspace(STRIP[-1][0], 0, 44)
    return np.concatenate([wing(np.column_stack([u, WING_TOP(u)])), nose(-0.004)(np.column_stack([x, np.interp(x, *np.array(STRIP).T)]))])


EDGE = bonnet_edge()


def _free(x, y):  # the bonnet as it would be without its edge
    field = 1 / (1 + np.exp((x - 0.43 - 0.17 * np.clip((y + 0.9) / 0.95, 0, 1)) / 0.022)) * smooth((y + 0.80) / 0.30)  # fades before the tip of the lamp: a dent would stand there
    return MIDDLE(y) - np.maximum(MIDDLE(y) - SHOULDER(np.maximum(y, -0.26)), -0.03) * (x / 0.79) ** 2.6 + 0.012 * field


bonnet = tied(_free, EDGE)
