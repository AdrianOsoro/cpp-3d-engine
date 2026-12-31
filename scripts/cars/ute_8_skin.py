"""The skin of a rounder ute, the eighth of its line, see round_skin.py. Its measures were read off photographs whose cameras were worked out from the wheels,
to about 2 cm."""
import numpy as np

from nets import tied
from round_skin import RoundSkin, Roof, Screen, smooth
from s70_skin import table

GAP = 0.0026  # each panel ends this far before the line between two
AXLES, TYRE, WIDE, RIM = 3.085, 0.388, 0.262, 0.2385
HALF = 0.905  # of the width, without the swelling over the wheels
NOSE, TAIL = -0.985, 4.170

# The line round the car, and how far the skin lies within it by height -----------------------------------------------------------------------------------
LINE = [(0, NOSE), (0.30, -0.958), (0.55, -0.885), (0.72, -0.795), (0.825, -0.685), (0.878, -0.55), (0.900, -0.42), (HALF, -0.30), (HALF, 3.60), (0.898, 3.95), (0.882, 4.06), (0.835, 4.135), (0.75, 4.155), (0.40, 4.167), (0, TAIL)]
SIDE = table([(0.42, 0.055), (0.50, 0.034), (0.56, 0.020), (0.70, 0.008), (0.85, 0.0), (1.00, 0.004), (1.14, 0.014), (1.22, 0.030), (1.275, 0.052), (1.31, 0.077), (1.50, 0.146), (1.70, 0.234), (1.78, 0.275)], 0.018)
FRONT = table([(0.40, 0.13), (0.46, 0.075), (0.50, 0.050), (0.575, 0.012), (0.62, 0.0), (0.88, 0.0), (0.925, 0.012), (0.955, 0.050), (0.99, 0.064), (1.08, 0.080), (1.16, 0.095), (1.30, 0.13)], 0.010)
REAR = table([(0.40, 0.03), (0.80, 0.010), (0.90, 0.0), (1.20, 0.0), (1.33, 0.014)], 0.02)
SHOULDER = table([(-0.60, 1.42), (-0.47, 1.30), (-0.36, 1.19), (-0.30, 1.166), (-0.20, 1.173), (-0.10, 1.186), (0.05, 1.220), (0.15, 1.254), (0.245, 1.298), (0.35, 1.332), (0.60, 1.36)], 0.02)  # height of the wing where it has rolled over


def swell(u, v):  # over the wheels
    far = np.minimum(np.hypot(u + 0.02, v - 0.42), np.hypot(u - AXLES, v - 0.42))
    return 0.022 * smooth((0.68 - far) / 0.15)


SKIN = RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.10, 0.42), (3.92, 0.22)), swell, SHOULDER, roll=0.09)
side, wing, nose, tail, u_at, u_behind = SKIN.side, SKIN.wing, SKIN.nose, SKIN.tail, SKIN.u_at, SKIN.u_behind
screen = Screen((0.125, 1.285), (0.735, 1.700), (0.752, 0.664), bow=(0.245, 0.120), rise=(0.045, -0.018))
roof = Roof(table([(0.60, 1.665), (0.735, 1.706), (0.90, 1.746), (1.15, 1.783), (1.55, 1.812), (2.00, 1.812), (2.25, 1.795), (2.40, 1.772), (2.50, 1.742)], 0.06), 0.555, 0.105)


# The bonnet, which has to meet the wings, the lamps and the frame of the grille ---------------------------------------------------------------------------
WING_TOP = table([(-1.12, 1.081), (-1.0, 1.100), (-0.80, 1.122), (-0.60, 1.140), (-0.47, 1.151), (-0.36, 1.162), (-0.30, 1.172), (-0.20, 1.198), (-0.10, 1.2255), (0.05, 1.271), (0.15, 1.320), (0.245, 1.385)], 0.012)  # v of the line between bonnet and wing, and of the lamps' upper edge
FRAME = [(0.0, 1.150), (0.355, 1.150), (0.412, 1.160), (0.455, 1.110)]  # the upper edge of the frame, (x, z)
MIDDLE = table([(-0.95, 1.112), (-0.83, 1.152), (-0.58, 1.206), (-0.34, 1.243), (0.0, 1.276), (0.30, 1.300)], 0.05)


def bonnet_edge():
    """From the foot of the windscreen along wing, lamp and frame to the middle of the nose: places on the skin."""
    lamp_ends = float(u_at(0.484))
    u = np.concatenate([np.linspace(0.245, -0.30, 34), np.linspace(-0.32, lamp_ends, 30)])
    beside = wing(np.column_stack([u, WING_TOP(u)]))
    ahead = nose(-0.004)(np.array(FRAME[2::-1]))
    middle = np.linspace(ahead[1], ahead[2], 12)[1:]
    return np.concatenate([beside, ahead[:2], middle])


EDGE = bonnet_edge()


def _free(x, y):  # the bonnet as it would be without its edge
    field = 1 / (1 + np.exp((x - 0.43 - 0.17 * np.clip((y + 0.9) / 0.95, 0, 1)) / 0.022))
    return MIDDLE(y) - np.maximum(MIDDLE(y) - SHOULDER(np.maximum(y, -0.32)), -0.03) * (x / 0.79) ** 2.6 + 0.012 * field


bonnet = tied(_free, EDGE)
