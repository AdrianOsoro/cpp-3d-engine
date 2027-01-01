"""The sports bar of the rounder ute's successor: on either side of the tub a flat frame with a slanting slot, and a flat piece across behind the roof."""
import numpy as np

from panels import block, box, panel, rounded

STUFF, TOP, FOOT = "satin black", 1.775, 1.366
FRAME = [(2.800, FOOT), (2.862, 1.500), (2.742, TOP), (2.572, TOP), (2.590, 1.500), (2.600, FOOT)]  # (y, z), from the foot behind round by the top
SLOT = [(2.742, 1.452), (2.765, 1.492), (2.690, 1.690), (2.648, 1.700), (2.652, 1.500), (2.680, 1.452)]
THICK, BEVEL = 0.100, 0.055


def leaning(z):  # how far out the frame's outer side stands: it follows the cab
    return np.interp(z, (FOOT, 1.45, TOP), (0.806, 0.788, 0.664))


def face(outer):
    def skin(uv):
        behind = np.interp(uv[:, 1], (FOOT, 1.500, TOP), (2.800, 2.862, 2.742))  # the frame's hind edge, towards which its outer side is bevelled
        x = leaning(uv[:, 1]) - (np.clip(uv[:, 0] - behind + BEVEL, 0, None) * 0.75 if outer else THICK)
        return np.column_stack([x, uv])
    return skin


def bar():
    bevel = [(y - BEVEL, z) for y, z in FRAME[:3]]
    for outer in (True, False):
        panel("bar frame", STUFF, face(outer), rounded(FRAME, [0.010, 0.03, 0.02, 0.01, 0.02, 0.01], 0.012), (1 if outer else -1, 0, 0), [rounded(SLOT, 0.012, 0.008)],
              roll=0.005, deep=THICK / 2 + 0.002, cell=0.02, folds=list(zip(bevel, bevel[1:])) if outer else (), mirror=True)
    block("bar across", STUFF, [(s * x, y, z) for s in (1, -1) for x, y, z in ((0.668, 2.590, TOP), (0.668, 2.728, TOP - 0.004), (0.640, 2.590, TOP - 0.050), (0.640, 2.745, TOP - 0.046), (0.42, 2.590, TOP + 0.010), (0.42, 2.722, TOP + 0.006))], 0.006)
    box("bar foot", STUFF, (0.690, 2.555, FOOT - 0.022), (0.812, 2.850, FOOT + 0.006), 0.008, True)
