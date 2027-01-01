"""The tub of the rounder ute's successor: its skin, its sides with the flares over the hind wheels, and the tailgate with the letters pressed into it. The corners
were measured in three photographs from behind that were solved together with one from the side; the published length says how far back they lie."""
import numpy as np

from cab import LEFT, wheel_house
from panels import box, grown, panel, rounded
from pressing import Pressed
from round_skin import RoundSkin, smooth
from signs import pressed_letters
from tub import Rolled
from ute_8_skin import AXLES, FRONT, GAP, HALF, REAR, SHOULDER, SIDE
from ute_8_skin import LINE as EIGHTH
from ute_9_flare import even, flare

HIND = (0, 1, 0)
FRONT_END, FLOOR, GATE = 2.541, 0.865, 0.704  # the tub's fore end and floor; half the tailgate
BENDS, EDGE, OVER, LOW = 1.292, 1.346, 0.110, 0.789  # where the metal begins to roll over, how high it gets, how far it goes on along itself; the tailgate's foot
LINE = [*EIGHTH[:11], (HALF, 3.55), (0.902, 3.75), (0.888, 3.95), (0.871, 4.08), (0.848, 4.160), (0.800, 4.205), (0.704, 4.232), (0.40, 4.258), (0, 4.266)]
CREASE = 1.180  # above it the side leans in, from the tail lamp forwards


def swell(u, v):
    far = np.hypot(np.asarray(u) - AXLES, np.asarray(v) - 0.42)
    below = 0.011 * smooth((CREASE - np.asarray(v)) / 0.035) * smooth((np.asarray(v) - 0.80) / 0.25) * smooth((np.asarray(u) - 3.30) / 0.25) * smooth((4.10 - np.asarray(u)) / 0.10)
    return 0.022 * smooth((0.72 - far) / 0.15) + below


SKIN = RoundSkin(LINE, (SIDE, FRONT, REAR), ((-0.34, 0.36), (4.02, 0.20)), swell, SHOULDER, roll=0.09, even=True)
side, u_behind = SKIN.side, SKIN.u_behind
TUB = Rolled(SKIN, BENDS, EDGE, OVER)

# The flare's edges, (u, z), from its foot before the wheel over the top to that behind it.
OUTER = even([(2.535, 0.500), (2.537, 0.600), (2.555, 0.720), (2.605, 0.840), (2.690, 0.960), (2.765, 1.035), (2.840, 1.072), (2.950, 1.084), (3.080, 1.087), (3.250, 1.085), (3.350, 1.075), (3.420, 1.050), (3.520, 0.945), (3.610, 0.800), (3.632, 0.740), (3.634, 0.600), (3.632, 0.500)])
INNER = even([(2.640, 0.480), (2.645, 0.560), (2.665, 0.660), (2.715, 0.760), (2.810, 0.880), (2.900, 0.938), (3.020, 0.955), (3.200, 0.955), (3.310, 0.944), (3.395, 0.886), (3.460, 0.800), (3.490, 0.740), (3.500, 0.600), (3.500, 0.480)])


def sides(lamp, lamp_round):
    """`lamp`: the outline of the tail lamp, from its foot at the tailgate outwards and up, and how round its corners are."""
    top, inner = BENDS + OVER, lamp[0][0]
    arch = (OUTER + INNER) / 2
    corner = float(u_behind(0.84))
    line = rounded([(FRONT_END, 0.480), *arch, (3.600, 0.590), (3.640, 0.592), (3.700, 0.735), (3.790, 0.765), (corner, 0.790), (inner, LOW), *lamp, (inner, top), (FRONT_END, top)],
                   [0.01, *[0.0] * len(arch), 0.01, 0.01, 0.04, 0.05, 0.05, 0.004, *lamp_round, 0.004, 0.006], 0.012)
    panel("tub side", "paint", TUB.side, grown(line, -GAP), (1, 0, 0.5), cell=0.016, deep=0.03, creases=(BENDS, CREASE, CREASE - 0.035), mirror=True)
    wheel_house(side, INNER, (AXLES, 0.42))
    flare(side, OUTER, INNER, (0, AXLES, 0.45))
    flap = rounded([(2.700, 1.100), (2.890, 1.100), (2.890, 1.245), (2.700, 1.245)], 0.03)
    panel("fuel flap", "paint", side, flap, LEFT, roll=0.004, deep=0.004, sunk=-0.0022)


# The tailgate ------------------------------------------------------------------------------------------------------------------------------------------
LIP, LIP_FOOT = ((0.0, 1.327), (0.50, 1.327), (0.655, 1.268)), 1.268  # under its upper edge the metal is drawn in sharply and comes back down to here
FOLD = ((0.0, 0.935), (0.40, 0.935), (0.690, 1.100))  # above this line it looks up a little, below it down
CHIN = 0.858  # and below this up again
HOLLOW = [(0.194, 1.262), (0.194, 1.228), (0.181, 1.179), (0.117, 1.143)]  # round the handle


def along(line, x):
    return np.interp(x, *np.array(line).T)


def pressed():
    def relief(uv):
        x, z = np.abs(uv[:, 0]), uv[:, 1]
        lip, fold = along(LIP, x), along(FOLD, x)
        deep = (lip - LIP_FOOT) / (LIP[0][1] - LIP_FOOT)
        up = np.clip((z - LIP_FOOT) / np.maximum(lip - LIP_FOOT, 1e-4), 0, 1)
        drawn = np.where((z > LIP_FOOT) & (z < lip), up, 0) * (x < LIP[-1][0])
        drawn = np.maximum(drawn, np.where((z >= lip) & (x < LIP[-1][0]), 1 - smooth((z - lip) / 0.012), 0))
        out = 0.012 * smooth((LIP_FOOT - z) / np.maximum(LIP_FOOT - fold, 1e-4))
        under = np.clip((fold - z) / np.maximum(fold - CHIN, 1e-4), 0, 1) - np.clip((CHIN - z) / (CHIN - LOW), 0, 1)
        calm = smooth((GATE + 0.002 - x) / 0.05)
        return (out - 0.028 * under * (z < fold)) * calm - 0.027 * drawn * deep

    skin = lambda uv: TUB.gate(uv) + np.outer(relief(uv), HIND)  # noqa: E731
    return Pressed(skin, rounded([*HOLLOW, *[(-x, z) for x, z in HOLLOW[::-1]]], [0.01, 0.02, 0.02, 0.02] + [0.02, 0.02, 0.02, 0.01], 0.012), 0.030, 0.018, (0, -1, 0))


def folds(skin):
    lines = [LIP, *[tuple((x, z + on) for x, z in LIP) for on in (0.003, 0.006, 0.009, 0.012)], ((0, LIP_FOOT), LIP[-1]), FOLD, ((0, CHIN), (GATE - 0.02, CHIN))]
    half = [pair for line in lines for pair in zip(line, line[1:])]
    return skin.folds() + half + [((-a[0], a[1]), (-b[0], b[1])) for a, b in half]


def handle(skin):
    """A black block with the third brake lamp along its top, a grip to reach under, and a frame for the name."""
    half = [(0.159, 1.310), (0.182, 1.274), (0.181, 1.201), (0.152, 1.176)]
    line = rounded([*half, *[(-x, z) for x, z in half[::-1]]], 0.008, 0.01)
    face = lambda out: lambda uv: np.stack([uv[:, 0], skin(np.array([(0.0, 1.240)]))[0, 1] + out - 0.10 * (uv[:, 1] - 1.240), uv[:, 1]], 1)  # noqa: E731
    lamp = rounded([(-0.138, 1.283), (0.138, 1.283), (0.138, 1.297), (-0.138, 1.297)], 0.003)
    plate = rounded([(-0.098, 1.204), (0.098, 1.204), (0.098, 1.247), (-0.098, 1.247)], 0.004)
    panel("gate handle", "satin black", face(0.036), line, HIND, [lamp, plate], roll=0.006, deep=0.040, cell=0.014, creases=(1.268,))
    panel("third brake lamp", "red lamp", face(0.032), grown(lamp, 0.001), HIND, roll=0.002, deep=0.01, cell=0.02)
    panel("gate name", "satin black", face(0.033), grown(plate, 0.001), HIND, roll=0.002, deep=0.01, cell=0.02)
    box("under the handle", "dark", (-0.150, 4.235, 1.150), (0.150, 4.262, 1.182), 0.006)


def tailgate():
    skin = pressed()
    top = BENDS + TUB.later + OVER
    gate = rounded([(-GATE, LOW), (GATE, LOW), (GATE, top), (-GATE, top)], [0.010, 0.010, 0.006, 0.006], 0.02)
    letters = pressed_letters("ute_9", "tailgate")
    holes = [grown(rounded(letter[0], 0.002, 0.004), -0.003) for letter in letters]
    panel("tailgate", "paint", skin, grown(gate, -GAP), (0, 1, 0.6), holes, cell=0.016, roll=0.004, deep=0.0055 if letters else 0.04, folds=folds(skin), creases=(BENDS + TUB.later,))
    for outer, *within in letters:
        panel("tailgate letter", "paint", skin, grown(rounded(outer, 0.002, 0.004), 0.004), HIND, roll=0.0005, deep=0.001, sunk=0.0045, cell=0.012)
        for line in within:
            panel("tailgate letter", "paint", skin, grown(rounded(line, 0.002, 0.004), 0.003), HIND, roll=0.004, deep=0.0055, cell=0.012)
    handle(skin)
    y = float(skin(np.array([(0.0, 0.905)]))[0, 1])
    box("camera's hood", "paint", (-0.022, y - 0.010, 0.900), (0.022, y + 0.024, 0.918), 0.005)
    box("camera", "gloss black", (-0.015, y - 0.010, 0.884), (0.015, y + 0.016, 0.904), 0.005)
    box("gate within", "black plastic", (-0.68, 4.150, FLOOR), (0.68, 4.180, EDGE - 0.012), 0.006)
