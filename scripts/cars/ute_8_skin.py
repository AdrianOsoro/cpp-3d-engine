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
REAR = table([(0.40, 0.03), (0.80, 0.010), (0.90, 0.0), (1.20, 0.0), (1.33, 0.014)], 0.02)
SHOULDER = table([(-0.54, 1.42), (-0.41, 1.30), (-0.30, 1.19), (-0.24, 1.170), (-0.16, 1.176), (-0.10, 1.186), (0.05, 1.220), (0.15, 1.254), (0.245, 1.298), (0.35, 1.332), (0.60, 1.36)], 0.02)  # height of the wing where it has rolled over


# The folds of the bumper, traced from photographs: (u, v)
LEDGE = [(-1.075, 0.655), (-1.030, 0.630), (-0.985, 0.616), (-0.870, 0.619), (-0.600, 0.622)]  # from the grille's frame to the fog lamp; below it the skin comes out again
HOLLOW = [(-1.524, 0.680), (-1.185, 0.672), (-1.140, 0.658), (-1.110, 0.624), (-1.055, 0.525), (-1.000, 0.463), (-0.930, 0.408), (-0.880, 0.375)]  # round the slot: here it goes in
CHIN = [(-1.524, 0.550), (-1.144, 0.553), (-1.094, 0.492), (-1.051, 0.449), (-1.000, 0.404), (-0.940, 0.360)]  # and here out again
SPEAR = [(-0.930, 0.546), (-0.750, 0.548), (-0.590, 0.553)], [(-0.930, 0.548), (-0.831, 0.560), (-0.744, 0.569), (-0.590, 0.573)]  # below the fog lamp: between these it faces down


LOW = [(-1.524, 0.490), (-1.324, 0.490), (-1.249, 0.486), (-1.194, 0.466), (-1.145, 0.437), (-1.094, 0.418), (-1.000, 0.403), (-0.913, 0.391), (-0.754, 0.384)]  # its lower edge


def above(line, u, v):  # how far from it, square to it
    line, at = np.array(line), np.stack([u, v], 1)[:, None]
    a, way = line[:-1], np.diff(line, axis=0)
    along = np.clip(((at - a) * way).sum(2) / (way ** 2).sum(1), 0, 1)[..., None]
    return np.linalg.norm(at - a - along * way, axis=2).min(1) * np.sign(v - np.interp(u, *line.T))


def folds(u, v):
    under, over = (np.interp(u, *np.array(line).T) for line in SPEAR)
    ledge = above(LEDGE, u, v)
    dent = smooth(ledge / 0.022) * (1 - smooth((ledge - 0.022) / 0.13)) * smooth((u + 1.10) / 0.05) * smooth((-0.56 - u) / 0.05)
    mouth = smooth(-above(HOLLOW, u, v) / 0.028) * smooth(above(CHIN, u, v) / 0.028 + 1) * smooth(above(LOW, u, v) / 0.04)  # they run out before the lower edge
    spear = smooth((v - under) / np.maximum(over - under, 0.002)) * (1 - smooth((v - over) / 0.045)) * np.clip((over - under - 0.002) / 0.018, 0, 1) * smooth((-0.57 - u) / 0.04)
    return 0.008 * spear - 0.018 * dent - 0.018 * mouth * smooth((-0.87 - u) / 0.05)


def swell(u, v):  # over the wheels
    far = np.minimum(np.hypot(u + 0.02, v - 0.42), np.hypot(u - AXLES, v - 0.42))
    return 0.022 * smooth((0.68 - far) / 0.15)


def round_skin(swell):
    return RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.10, 0.42), (3.92, 0.22)), swell, SHOULDER, roll=0.09)


SKIN, UNFOLDED = round_skin(lambda u, v: swell(u, v) + folds(u, v)), round_skin(swell)
side, wing, nose, tail, u_at, u_behind = SKIN.side, SKIN.wing, SKIN.nose, SKIN.tail, SKIN.u_at, SKIN.u_behind
screen = Screen((0.125, 1.285), (0.735, 1.700), (0.752, 0.664), bow=(0.245, 0.120), rise=(0.045, -0.018))
roof = Roof(table([(0.60, 1.665), (0.735, 1.706), (0.90, 1.746), (1.15, 1.783), (1.55, 1.812), (2.00, 1.812), (2.25, 1.795), (2.40, 1.772), (2.50, 1.742)], 0.06), 0.555, 0.105)


# The bonnet, which has to meet the wings, the lamps and the frame of the grille ---------------------------------------------------------------------------
WING_TOP = table([(-1.06, 1.060), (-1.0, 1.068), (-0.87, 1.087), (-0.73, 1.103), (-0.59, 1.120), (-0.48, 1.131), (-0.38, 1.143), (-0.295, 1.153), (-0.24, 1.170), (-0.17, 1.198), (-0.10, 1.2255), (0.05, 1.271), (0.15, 1.320), (0.245, 1.385)], 0.012)  # v of the line between bonnet and wing, and of the lamps' upper edge
STRIP = [(0.0, 1.108), (0.150, 1.105), (0.260, 1.102), (0.320, 1.101), (0.343, 1.112), (0.362, 1.118), (0.425, 1.1195), (0.449, 1.110), (0.467, 1.088), (0.474, 1.074)]  # the upper edge of the bright strip that closes with the bonnet, (x, z)
MIDDLE = table([(-0.90, 1.098), (-0.87, 1.114), (-0.80, 1.146), (-0.58, 1.206), (-0.34, 1.243), (0.0, 1.276), (0.30, 1.300)], 0.05)


def bonnet_edge():
    """From the foot of the windscreen along wing, lamp and strip to the middle of the nose: places on the skin."""
    u = np.concatenate([np.linspace(0.245, -0.25, 32), np.linspace(-0.27, float(u_at(0.482)), 32)])
    x = np.linspace(STRIP[-1][0], 0, 44)
    return np.concatenate([wing(np.column_stack([u, WING_TOP(u)])), nose(-0.004)(np.column_stack([x, np.interp(x, *np.array(STRIP).T)]))])


EDGE = bonnet_edge()


def _free(x, y):  # the bonnet as it would be without its edge
    field = 1 / (1 + np.exp((x - 0.43 - 0.17 * np.clip((y + 0.9) / 0.95, 0, 1)) / 0.022))
    return MIDDLE(y) - np.maximum(MIDDLE(y) - SHOULDER(np.maximum(y, -0.26)), -0.03) * (x / 0.79) ** 2.6 + 0.012 * field


bonnet = tied(_free, EDGE)
