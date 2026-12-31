"""The rounder ute's outside mirrors: a gloss black cap that falls away to its outer end, and under that a clear indicator which goes round the end. Traced from
ahead and from both sides on photographs."""
import numpy as np

from mirrors import Mirror
from panels import keep_ring, ring, sweep

CAP = [(0.843, 1.322), (0.852, 1.419), (0.912, 1.418), (0.963, 1.414), (1.001, 1.404), (1.040, 1.388), (1.057, 1.368), (1.065, 1.350)]
SHELL = [(1.066, 1.304), (1.043, 1.278), (0.985, 1.264), (0.880, 1.264), (0.846, 1.285)]
DEPTH = [(0.0, 0.10), (0.003, 0.30), (0.012, 0.52), (0.030, 0.72), (0.055, 0.86), (0.085, 0.95), (0.125, 1.0), (0.152, 0.99)]
MIRROR = Mirror([*CAP, *SHELL], [0.012, 0.022, 0.05, 0.1, 0.1, 0.03, 0.03, 0.02, 0.012, 0.03, 0.05, 0.03, 0.02], (0.925, 0.510, 1.338), DEPTH, swept=0.20)


def seam(x):  # the cap's lower edge: level, and down at its inner end
    return np.interp(x, [0.843, 0.885, 0.915, 1.07], [1.318, 1.345, 1.352, 1.349])


def mirrors():
    x, z = MIRROR.line.T
    MIRROR.build("black plastic", "gloss black", z > seam(x))
    lamp = (z < 1.3425) & (z > 1.308) & (x > 1.0)
    for name, stuff, out in (("indicator", "lamp bowl", 0.0008), ("indicator lens", "clear", 0.0030)):
        keep_ring(name, stuff, [MIRROR.at(d, g, out) for d, g in MIRROR.depth[2:7]], lamp)
    sweep("mirror arm", "black plastic", [(0.800, 0.560, 1.280), (0.845, 0.562, 1.281), (0.880, 0.568, 1.284), (0.920, 0.580, 1.290)], ring(0.055, 28, 0.40), (0, 1, 0), mirror=True)
