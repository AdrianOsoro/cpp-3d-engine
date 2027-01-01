"""What the rounder ute's successor carries along its sides: mirrors whose cap comes to a point over a clear lamp, on a flat foot, and steps with a sloping deck.
The mirror was traced from straight ahead, the step from straight beside, with the number plate and the wheelbase as rulers."""
import numpy as np

from cab import mud_flap, running_board
from mirrors import Shell
from panels import block, box, grown, panel
from ute_8_body import sill

OUTLINE = [(0.886, 1.416), (0.897, 1.434), (0.954, 1.436), (1.020, 1.431), (1.071, 1.413), (1.097, 1.394), (1.115, 1.370), (1.122, 1.346), (1.121, 1.324),
           (1.108, 1.303), (1.077, 1.274), (1.036, 1.260), (0.958, 1.259), (0.886, 1.302)]
ROUND = [0.012, 0.015, 0.1, 0.1, 0.06, 0.04, 0.03, 0.03, 0.03, 0.04, 0.06, 0.05, 0.01, 0.012]
DEPTH = [(0.0, 0.10), (0.003, 0.30), (0.010, 0.52), (0.026, 0.73), (0.050, 0.87), (0.085, 0.955), (0.130, 1.0), (0.165, 0.99)]
MIRROR = Shell(OUTLINE, ROUND, (0.960, 0.560, 1.340), DEPTH, swept=0.26)
FOOT = 1.306  # below this height it is a flat foot, which goes on to the door
# The seams, from their outer to their inner end: the cap's lower edge is level, and comes down to the corner; the foot's upper one is level all along.
CAP = (1.3625, [(1.112, 1.3620), (1.060, 1.3610), (0.990, 1.3590), (0.945, 1.3500), (0.905, 1.3360)], 1.3290)
BAND = (FOOT, [(1.095, FOOT), (1.030, FOOT), (0.960, FOOT), (0.900, FOOT)], FOOT)


def mirrors():
    for name, stuff, line, out in (("mirror cap", "gloss black", MIRROR.part(above=CAP), 0.0035), ("mirror", "satin black", MIRROR.part(BAND, CAP), 0.0), ("mirror foot", "black plastic", MIRROR.part(below=BAND), 0.0025)):
        panel(name, stuff, MIRROR.skin, grown(line, -0.0008), MIRROR.outwards, roll=0.003, deep=0.010, sunk=-out, cell=0.007, mirror=True)
    top, low = (1.3530, 1.3175)
    within = [(1.108, low), (1.060, low), (1.022, low + 0.001), (1.030, low + 0.014), (1.052, 1.346), (1.075, top - 0.001), (1.108, top)]
    dense = np.linspace(0, len(within) - 1, 73)
    within = np.column_stack([np.interp(dense, range(len(within)), np.array(within)[:, k]) for k in range(2)])
    lamp = np.concatenate([MIRROR.walk(MIRROR.hits(top, True), MIRROR.hits(low, True)), MIRROR.flat(within)])
    lamp[:, 0] = np.minimum(lamp[:, 0], lamp[:, 0].max() - 0.020)
    bends = []  # it is narrow, so along its length it needs places of its own to lie on the curve
    for share in (0.25, 0.5, 0.75):
        z = low + share * (top - low)
        line = np.concatenate([MIRROR.flat([(x, z) for x in np.linspace(1.052, 1.108, 8)]), MIRROR.walk(MIRROR.hits(z, True), MIRROR.hits(z, True) + 0.5)[:1] - (0.024, 0)])
        bends += list(zip(line, line[1:]))
    panel("indicator", "frosted", MIRROR.skin, lamp, MIRROR.outwards, roll=0.001, deep=0.002, sunk=-0.0016, cell=0.004, folds=bends, mirror=True)
    panel("indicator lens", "clear", MIRROR.skin, grown(lamp, 0.001), MIRROR.outwards, roll=0.002, deep=0.004, sunk=-0.0042, cell=0.004, folds=bends, mirror=True)
    MIRROR.glass()
    block("mirror arm", "black plastic", [(0.9565, 0.566, FOOT - 0.002), (0.9565, 0.558, FOOT - 0.012), (0.9565, 0.575, 1.258), (0.9565, 0.690, FOOT - 0.002), (0.9565, 0.690, 1.258),
                                          (0.800, 0.540, FOOT - 0.004), (0.800, 0.532, FOOT - 0.014), (0.800, 0.550, 1.246), (0.800, 0.680, FOOT - 0.004), (0.800, 0.680, 1.246)], 0.004, True)
    box("mirror camera", "gloss black", (1.023, 0.612, 1.253), (1.041, 0.632, 1.270), 0.004, True)


def steps():
    """From under the doors the deck slopes outwards to a row of small teeth; a deep edge closes it."""
    fore, hind = 0.566, 2.510
    running_board([(0.78, 0.345), (0.915, 0.322), (0.940, 0.330), (0.946, 0.362), (0.938, 0.372), (0.916, 0.374), (0.800, 0.438), (0.78, 0.440)], fore, hind)
    for y in np.arange(fore + 0.13, hind - 0.11, 0.054):
        block("step tooth", "black plastic", [(x, y + along, z) for along, top in ((-0.017, 0.0), (-0.011, 0.007), (0.011, 0.007), (0.017, 0.0)) for x, z in ((0.913, 0.370), (0.932, 0.366), (0.915, 0.374 + top), (0.928, 0.373 + top))], 0.001, True)


def outside():
    sill()
    steps()
    mirrors()
    mud_flap(0.500, 0.66, 0.930, 0.56)
