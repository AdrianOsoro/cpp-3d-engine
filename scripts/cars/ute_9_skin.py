"""The skin of the rounder ute's successor, the ninth of its line. Behind the front wheels it is the eighth's own, see ute_8_skin.py: photographs of both cars
showed the same doors, windows and roof. The nose is new. Its corners were worked out from four photographs together, tied to the wheels, the cab and the
length ahead of the front axle; a number plate on one of them, which had no say in that, then came out right to within a hundredth."""
import numpy as np

from nets import tied
from round_skin import RoundSkin, smooth
from s70_skin import table
from ute_8_skin import AXLES, HALF, REAR, SIDE
from ute_8_skin import LINE as EIGHTH
from ute_8_skin import SHOULDER as EIGHTHS_SHOULDER
from ute_8_skin import WING_TOP as EIGHTHS_WING_TOP
from ute_8_skin import narrows

LINE = [(0, -0.978), (0.20, -0.974), (0.35, -0.958), (0.455, -0.930), (0.54, -0.885), (0.64, -0.812), (0.72, -0.737), (0.80, -0.648), (0.855, -0.570), (0.885, -0.50), (0.902, -0.42), (0.908, -0.33), (0.908, -0.20), (HALF, -0.05), (HALF, 3.60), *EIGHTH[12:]]
FRONT = table([(0.36, 0.14), (0.42, 0.085), (0.47, 0.035), (0.52, 0.010), (0.58, 0.0), (0.80, 0.0), (0.85, 0.040), (0.90, 0.066), (1.00, 0.070), (1.08, 0.066), (1.14, 0.066), (1.30, 0.14)], 0.012)
SEAM = table([(-0.60, 1.195), (-0.37, 1.186), (-0.298, 1.204), (-0.179, 1.216), (0.002, 1.230), (0.100, 1.238), (0.136, 1.247), (0.20, 1.265)], 0.02)  # height of the line between bonnet and wing
LEAN = 1.17  # how far the wing has rolled over there


def swell(u, v):  # over the hind wheels, and behind the front ones, where the eighth's doors begin
    far = np.hypot(u - AXLES, v - 0.42), np.where(np.asarray(u) > -0.02, np.hypot(np.asarray(u) + 0.02, v - 0.42), np.abs(v - 0.42))
    return 0.022 * (smooth((0.68 - far[0]) / 0.15) + smooth((0.68 - far[1]) / 0.15) * smooth((u + 0.05) / 0.35)) - narrows(u, v) * smooth(np.asarray(u) / 0.25)


SHOULDER = table([(-0.60, 1.202), (-0.37, 1.193), (-0.298, 1.211), (-0.179, 1.223), (-0.05, 1.236), (0.05, 1.252), (0.15, 1.275), (0.25, 1.304), (0.35, 1.337)], 0.03)  # almost straight from the tip of the lamp to the pillar


def shoulder(u):
    mine = smooth((0.36 - np.asarray(u, float)) / 0.10)
    return SHOULDER(u) * mine + EIGHTHS_SHOULDER(u) * (1 - mine)


SKIN = RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.34, 0.36), (3.92, 0.22)), swell, shoulder, roll=0.09, even=True)
side, wing, nose, tail, u_at, u_behind = SKIN.side, SKIN.wing, SKIN.nose, SKIN.tail, SKIN.u_at, SKIN.u_behind


def WING_TOP(u):  # v of the line between bonnet and wing, and of the foot of the windscreen
    u = np.asarray(u, float)
    mine = smooth((0.245 - u) / 0.11)  # behind this the line turns inwards, up to the foot of the windscreen
    return (SKIN.over(u, LEAN) + (SEAM(u) - SHOULDER(u) + 0.007) * smooth((u + 0.10) / 0.10)) * mine + EIGHTHS_WING_TOP(u) * (1 - mine)


def from_ahead(skin, z):
    """`skin(uv)` as something that is cut out by (x, z) as seen from ahead. The nose leans back within its line, so its true x is asked for at the height z."""
    a = np.linspace(0, 1.0, 500)
    true = skin(np.column_stack([a, np.full(500, z)]))[:, 0]
    return lambda xz: skin(np.column_stack([np.sign(xz[:, 0]) * np.interp(np.abs(xz[:, 0]), true, a), xz[:, 1]]))


def corners(places):  # from places that were measured, (x, y, z), to what `facets.py` wants; those with x = 0 lie in the middle
    found = {name: SKIN.stands_out(place) for name, place in places.items()}
    return {name: (u, z, out) if places[name][0] else (SKIN.ahead - 0.02, z, out) for name, (u, z, out) in found.items()}


def fenced(places, names, by=0.030):
    """The same with a fence: each corner of the outline `names`, given in turn, once more a little outside it. Beyond the last corners the faces end, and a
    panel that is cut out along them would be torn there."""
    line = np.array([places[n][:2] for n in names])
    ahead, behind = np.roll(line, -1, 0) - line, line - np.roll(line, 1, 0)
    turns = 1 if (line[:, 0] * np.roll(line[:, 1], -1) - np.roll(line[:, 0], -1) * line[:, 1]).sum() > 0 else -1
    out = [np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None] * turns for way in (ahead, behind)]
    out = (out[0] + out[1]) / np.maximum(1 + (out[0] * out[1]).sum(1), 0.5)[:, None] * by
    return places | {"beyond " + n: (*(places[n][:2] + o), places[n][2]) for n, o in zip(names, out) if places[n][0] > SKIN.ahead}


def with_faces(faces):
    """The same skin with creased faces on it, see facets.py."""
    return RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.34, 0.36), (3.92, 0.22)), lambda u, v: swell(u, v) + faces(u, v), shoulder, roll=0.09, even=True)


# The bonnet: its edge goes along the wing, the lamp and the bar between the lamps to the middle of the nose ------------------------------------------------
LAMP_TOP = [(-0.387, 1.173), (-0.60, 1.153), (-0.85, 1.134), (-1.050, 1.1215)]  # (u, z), from the lamp's hind tip forwards
BAR_TOP = 1.1235
MIDDLE = table([(-0.92, 1.128), (-0.88, 1.146), (-0.80, 1.180), (-0.70, 1.212), (-0.58, 1.243), (-0.42, 1.276), (-0.25, 1.296), (-0.05, 1.312), (0.15, 1.322), (0.30, 1.325)], 0.05)


def bonnet_edge():
    along, x = np.linspace(0.245, -0.36, 40), np.linspace(0.480, 0, 30)
    lamp = np.linspace(-0.40, -1.045, 40)
    return np.concatenate([wing(np.column_stack([along, WING_TOP(along)])), side(np.column_stack([lamp, np.interp(-lamp, -np.array(LAMP_TOP)[:, 0], np.array(LAMP_TOP)[:, 1])])), nose()(np.column_stack([x, np.full(30, BAR_TOP)]))])


EDGE = bonnet_edge()
# Across the bonnet at y, from the middle outwards: the low field between the shoulders, the rim of the shoulder, its crest, and then down to the edge.
RIM = [table(line, 0.05) for line in (
    [(-0.90, 0.20), (-0.84, 0.25), (-0.75, 0.31), (-0.68, 0.375), (-0.57, 0.45), (-0.42, 0.55), (-0.10, 0.635), (0.20, 0.68), (0.30, 0.69)],
    [(-0.90, 1.133), (-0.84, 1.163), (-0.75, 1.197), (-0.68, 1.217), (-0.57, 1.243), (-0.42, 1.270), (-0.10, 1.306), (0.20, 1.322), (0.30, 1.325)])]
CREST = [table(line, 0.05) for line in (
    [(-0.90, 0.43), (-0.87, 0.480), (-0.82, 0.524), (-0.69, 0.570), (-0.57, 0.600), (-0.42, 0.634), (-0.23, 0.695), (-0.10, 0.735), (0.20, 0.765), (0.30, 0.770)],
    [(-0.90, 1.126), (-0.87, 1.137), (-0.82, 1.170), (-0.69, 1.209), (-0.57, 1.227), (-0.42, 1.248), (-0.23, 1.280), (-0.10, 1.296), (0.20, 1.306), (0.30, 1.308)])]
DROP = table([(-0.80, 0.0), (-0.72, 0.004), (-0.57, 0.012), (-0.42, 0.017), (0.30, 0.020)], 0.04)  # how far the field lies below the rim


def _across(x, y):
    back = np.argsort(EDGE[:, 1], kind="stable")
    end = [np.interp(y, EDGE[back, 1], EDGE[back, k]) for k in (0, 2)]
    crest = np.minimum(CREST[0](y), 0.94 * end[0])
    rim = np.minimum(RIM[0](y), 0.90 * crest)
    at = [0 * x, rim - 0.055, rim, crest, end[0]]
    high = [MIDDLE(y), RIM[1](y) - DROP(y), RIM[1](y), CREST[1](y), end[1]]
    out = high[0]
    for a, b, za, zb in zip(at, at[1:], high, high[1:]):
        out = np.where(x > a, za + (zb - za) * (x - a) / np.maximum(b - a, 0.005), out)
    return out


def _free(x, y):
    """The creased bonnet, every edge a little round. Towards the bar between the lamps its creases run out into a smooth lip."""
    lip = MIDDLE(y) + 0.010 - np.maximum(MIDDLE(y) - SEAM(np.maximum(y, -0.36)), 0.0) * (x / 0.83) ** 3.0
    creased = smooth((y + 0.86) / 0.16)
    return lip * (1 - creased) + creased * sum(w * _across(np.abs(x + d), y) for d, w in ((-0.014, 0.12), (-0.007, 0.23), (0, 0.30), (0.007, 0.23), (0.014, 0.12)))


def bonnet_folds():
    """Along the foot of each shoulder's inner side, its rim and its crest, for the net of the bonnet: (x, y)."""
    y = np.linspace(-0.74, 0.20, 24)
    lines = [np.column_stack([x, y]) for x in (RIM[0](y) - 0.055, RIM[0](y), CREST[0](y))]
    pairs = [(tuple(a), tuple(b)) for line in lines for a, b in zip(line, line[1:])]
    return pairs + [((-a[0], a[1]), (-b[0], b[1])) for a, b in pairs]


bonnet = tied(_free, EDGE)
