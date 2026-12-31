"""The skin of a square-nosed ute, the sixth of its line, see round_skin.py. Its measures were read off three photographs whose cameras were worked out
together, from the wheels and from places that two of them show, to about 2 cm."""
import numpy as np

from nets import tied
from round_skin import RoundSkin, Roof, Screen, smooth
from s70_skin import table

GAP = 0.0026  # each panel ends this far before the line between two
AXLES, TYRE, WIDE, RIM = 3.270, 0.388, 0.255, 0.229
HALF = 0.905  # of the width, without the arches over the wheels

LINE = [(0, -0.868), (0.30, -0.850), (0.47, -0.808), (0.65, -0.738), (0.79, -0.650), (0.855, -0.535), (0.888, -0.39), (HALF, -0.22), (HALF, 3.70), (0.893, 3.95), (0.872, 4.12), (0.845, 4.235), (0.80, 4.330), (0.74, 4.376), (0.40, 4.390), (0, 4.392)]
SIDE = table([(0.42, 0.070), (0.50, 0.058), (0.56, 0.043), (0.70, 0.016), (0.85, 0.003), (0.95, 0.0), (1.05, 0.005), (1.15, 0.024), (1.22, 0.046), (1.28, 0.078), (1.305, 0.095), (1.50, 0.174), (1.745, 0.280), (1.82, 0.315)], 0.022)
FRONT = table([(0.36, 0.13), (0.42, 0.070), (0.48, 0.030), (0.55, 0.006), (0.62, 0.0), (0.80, 0.0), (0.90, 0.020), (1.00, 0.034), (1.10, 0.050), (1.16, 0.064), (1.30, 0.10)], 0.018)
REAR = table([(0.40, 0.03), (0.78, 0.006), (0.90, 0.0), (1.24, 0.004), (1.38, 0.024)], 0.02)
SHOULDER = table([(-0.95, 1.46), (-0.84, 1.34), (-0.74, 1.240), (-0.62, 1.207), (-0.45, 1.225), (-0.31, 1.245), (-0.18, 1.265), (0.08, 1.302), (0.35, 1.332), (0.60, 1.36)], 0.025)  # height of the wing where it has rolled over


HOLLOW = table([(0.60, 0.690), (0.70, 0.740), (0.818, 0.798), (0.938, 0.845), (1.03, 0.868), (1.144, 0.882), (1.394, 0.898), (1.646, 0.910), (2.166, 0.932), (2.60, 0.953)], 0.03)  # the crease across the doors
LEANS = table([(0.70, 0.030), (0.90, 0.070), (1.15, 0.060), (2.03, 0.072), (2.17, 0.095), (2.30, 0.135), (2.50, 0.200)], 0.03)  # how far below it the metal leans inwards


def swell(u, v):  # out over the wheels, and in below the crease of the doors, from which it comes out again slowly
    far = np.minimum(np.hypot(u, v - 0.40), np.hypot(u - AXLES, v - 0.42))
    below, leans = HOLLOW(u) - v, LEANS(u)
    hollow = (1 - (1 - np.clip(below / leans, 0, 1)) ** 2) * (1 - smooth((below - leans) / 0.20)) * smooth((u - 0.68) / 0.15) * smooth((2.55 - u) / 0.40)
    return 0.030 * smooth((0.74 - far) / 0.16) - 0.015 * hollow


SKIN = RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.08, 0.42), (4.02, 0.24)), swell, SHOULDER, roll=0.12, even=True)
side, wing, nose, tail, u_at, u_behind = SKIN.side, SKIN.wing, SKIN.nose, SKIN.tail, SKIN.u_at, SKIN.u_behind
screen = Screen((0.335, 1.315), (1.130, 1.722), (0.715, 0.598), bow=(0.195, 0.105), rise=(-0.004, -0.022))
_roof = Roof(table([(1.00, 1.680), (1.13, 1.727), (1.28, 1.766), (1.55, 1.805), (1.83, 1.825), (2.12, 1.832), (2.40, 1.825), (2.60, 1.803), (2.72, 1.772), (2.80, 1.740)], 0.06), 0.530, 0.105)


def roof(at):
    """The roof, whose fore edge comes down to the glass: that bends more from side to side than the roof does by itself."""
    places = _roof(at)
    places[:, 2] -= _OVER(np.minimum(np.abs(at[:, 0]), 0.59)) * (1 - smooth((at[:, 1] - _LEAD(np.minimum(np.abs(at[:, 0]), 0.59))) / 0.28))
    return places


_top = screen(np.column_stack([np.linspace(0, 0.59, 30), np.ones(30)]))
_LEAD, _OVER = (lambda x: np.interp(x, _top[:, 0], _top[:, 1])), (lambda x: np.interp(x, _top[:, 0], _roof(_top[:, :2])[:, 2] - _top[:, 2] - 0.002))
roof.fold = _roof.fold


# The bonnet, which has to meet the wings, the lamps and the grille ------------------------------------------------------------------------------------------
LAMP_FORE = [(0.470, 1.104), (0.568, 1.110)]  # the lamps' upper edge on the nose, (x, z)
LAMP_TOP = [(-0.830, 1.113), (-0.740, 1.117), (-0.678, 1.118), (-0.594, 1.113), (-0.544, 1.101), (-0.521, 1.084)]  # and on round the corner, (u, z) on the skin
SEAM = -0.678  # there the line between bonnet and wing leaves the lamp
def wing_top(u):  # v of that line: from the lamp's edge over the shoulder, and along the top of the wing
    turned = smooth((np.asarray(u, float) - SEAM) / 0.20)
    return 1.117 * (1 - turned) + SKIN.over(np.maximum(u, -0.74), 1.05 + 0.45 * smooth((np.asarray(u, float) + 0.55) / 0.60)) * turned


MIDDLE = table([(-0.87, 1.116), (-0.80, 1.128), (-0.70, 1.158), (-0.50, 1.208), (-0.30, 1.247), (0.0, 1.285), (0.34, 1.312)], 0.05)


def bonnet_edge():
    """From the foot of the windscreen along wing, lamp and grille to the middle of the nose: places on the skin."""
    u = np.linspace(0.42, SEAM, 60)
    beside = wing(np.column_stack([u, wing_top(u)]))
    ahead = nose(-0.004)(np.array([*LAMP_FORE[::-1], (0.455, 1.108), (0.420, 1.116), (0.300, 1.120), (0.150, 1.122), (0.0, 1.122)]))
    return np.concatenate([beside, side(np.array(LAMP_TOP[1::-1])), ahead])


EDGE = bonnet_edge()


def _free(x, y):  # the bonnet as it would be without its edge: a broad middle that stands up between two raised sides, gone before the nose
    raised = 1 / (1 + np.exp(-(x - 0.40 - 0.16 * np.clip((y + 0.85) / 1.1, 0, 1)) / 0.018))
    dome = 1 / (1 + np.exp((np.abs(x) - 0.250 - 0.040 * np.clip((y + 0.75) / 1.0, 0, 1)) / 0.0075)) * smooth((y + 0.775) / 0.13)
    return MIDDLE(y) + (SHOULDER(np.maximum(y, -0.45)) - MIDDLE(y)) * (x / 0.80) ** 4 + 0.006 * raised + 0.014 * dome


bonnet = tied(_free, EDGE, over=0.16)
