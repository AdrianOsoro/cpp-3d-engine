"""The rounder ute's grille: the bright frame, open above, where a bright strip on the bonnet's edge closes it, and what it holds. Every edge was traced from
photographs onto the skin; three of them agreed to within half a centimetre. All places are (x, z) as seen from ahead."""
import numpy as np

from panels import both, circle, grown, panel, rounded, sweep
from ute_8_skin import STRIP, nose

FORE = (0, -1, 0)
FRAME = [(0.455, 1.049), (0.476, 1.007), (0.496, 0.973), (0.524, 0.940), (0.550, 0.922), (0.583, 0.917), (0.597, 0.899), (0.608, 0.864), (0.611, 0.835), (0.605, 0.798), (0.593, 0.760), (0.575, 0.715), (0.556, 0.679), (0.538, 0.665), (0.515, 0.660), (0.460, 0.660), (0.442, 0.669), (0.414, 0.682), (0.380, 0.689), (0.340, 0.692), (0.200, 0.697)]  # outside, downwards
HOLE = [(0.388, 1.041), (0.415, 1.000), (0.455, 0.948), (0.490, 0.902), (0.508, 0.868), (0.513, 0.845), (0.511, 0.820), (0.499, 0.785), (0.480, 0.750), (0.454, 0.732), (0.425, 0.727), (0.330, 0.725), (0.200, 0.728)]  # and inside
UNDER_STRIP = [(0.441, 1.060), (0.392, 1.051), (0.373, 1.055), (0.355, 1.063), (0.300, 1.066), (0.150, 1.068)]


def mirrored(line):
    return [(-x, z) for x, z in line]


def frame():
    line = [*FRAME, *mirrored(FRAME)[::-1], *mirrored(HOLE), *HOLE[::-1]]
    panel("bright frame", "chrome", nose(), grown(rounded(line, 0.006, 0.015), -0.001), FORE, roll=0.007, deep=0.05, sunk=-0.008, cell=0.012)
    strip = [*mirrored(STRIP[:0:-1]), *STRIP[1:], *UNDER_STRIP, *mirrored(UNDER_STRIP)[::-1]]
    panel("bright strip", "chrome", nose(), grown(rounded(strip, 0.005, 0.015), -0.0015), FORE, roll=0.006, deep=0.05, sunk=-0.008, cell=0.012)


def face():
    """Glossy black, with three openings: two above, on either side of a bright line, and one below the broad band."""
    upper = rounded(both([(0.310, 1.028), (0.335, 1.021), (0.351, 1.000), (0.365, 0.970), (0.359, 0.963)]), 0.004, 0.02)
    middle = rounded(both([(0.385, 0.951), (0.432, 0.946), (0.452, 0.922), (0.462, 0.903)]), 0.005, 0.02)
    lower = rounded(both([(0.236, 0.825), (0.352, 0.809), (0.390, 0.779), (0.425, 0.742)]), 0.008, 0.02)
    line = rounded(both([(0.350, 1.056), *HOLE[:-1]]), 0.006, 0.02)
    panel("grille face", "gloss black", nose(), grown(line, 0.006), FORE, [upper, middle, lower], roll=0.004, deep=0.035, sunk=0.014, cell=0.018)
    panel("behind the grille", "dark", nose(0.065), grown(line, 0.01), FORE, cell=0.05)
    cheek = rounded([(0.336, 1.035), (0.384, 1.034), (0.402, 1.002), (0.421, 0.959), (0.378, 0.957), (0.355, 1.004)], 0.004, 0.02)
    panel("grille cheek", "rim silver", nose(), cheek, FORE, roll=0.002, deep=0.01, sunk=0.009, cell=0.02, mirror=True)
    line_across(0.345, 1.033, 0.0032, 0.007, "rim silver")
    line_across(0.366, 0.9575, 0.0018, 0.007, "rim silver")
    line_across(0.480, 0.896, 0.0030, 0.007, "satin")


def line_across(wide, z, half, back, stuff):
    x = np.linspace(-wide, wide, 40)
    sweep("grille line", stuff, nose(back)(np.column_stack([x, np.full(40, z)])), [(-half * 2.4, -half), (half * 2.4, -half), (half * 2.4, half), (-half * 2.4, half)], (0, 0, 1))


def mesh():
    for wide, z in ((0.342, 1.006), (0.352, 0.987), (0.445, 0.930), (0.360, 0.800), (0.395, 0.764)):
        line_across(wide, z, 0.0022, 0.024, "gloss black")
    for z in np.arange(0.750, 1.03, 0.0125):
        if z < 0.82 or z > 0.905:
            line_across(0.40 if z < 0.96 else 0.35, z, 0.0012, 0.044, "black plastic")
    for x in np.arange(-0.44, 0.441, 0.11):
        for low, high in ((0.960, 1.030), (0.900, 0.952), (0.740, 0.825)):
            if abs(x) < (0.35 if low > 0.95 else 0.43):
                sweep("grille rib", "black plastic", nose(0.028)(np.array([(x, low), (x, (low + high) / 2), (x, high)])), [(-0.0015, -0.006), (0.0015, -0.006), (0.0015, 0.006), (-0.0015, 0.006)], (0, -1, 0))


def badge():
    """A plain one: whose car it is, it does not say."""
    oval = circle((0, 0), 1, 64) * (0.101, 0.067) + (0, 0.979)
    panel("badge", "gloss black", nose(-0.012), oval, FORE, roll=0.006, deep=0.03, cell=0.02)
    ring = circle((0, 0), 1, 64) * (0.084, 0.054) + (0, 0.979)
    sweep("badge ring", "chrome", nose(-0.014)(ring), [(-0.006, -0.006), (0.006, -0.006), (0.004, 0.006), (-0.004, 0.006)], (0, -1, 0), closed=True)


def grille():
    for build in (frame, face, mesh, badge):
        build()
