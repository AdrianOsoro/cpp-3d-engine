"""The openings in the sedan's nose, as its sporty version has them in Australia: a wide mouth and two narrow gaps above it, and a vent at each corner, all behind nets
of flat six-cornered cells; under them a silver blade from corner to corner. Every edge was projected from a photograph onto the skin; all places are (u, v) on it."""
import numpy as np

from panels import box, grown, inside, panel, rounded, sweep
from sedan_8_skin import AHEAD, ahead, nose, whole

FORE = (0, -1, 0)
BEAK = [(-1.050, 0.650), (-1.120, 0.647), (-1.198, 0.637), (-1.317, 0.599), (-1.387, 0.559), (-1.433, 0.530), (-1.478, 0.520), (AHEAD, 0.519)]  # the lower edge of the painted beak
BAR_TOP, BAR_LOW = 0.548, 0.514  # the bar from pillar to pillar, over the mouth
PILLAR_IN = [(-1.194, BAR_LOW), (-1.144, 0.498), (-1.086, 0.408), (-1.040, 0.311), (-1.034, 0.300)]  # beside the mouth
PILLAR_OUT = [(-1.054, 0.645), (-1.080, 0.612), (-1.128, 0.556), (-1.102, 0.507), (-1.016, 0.396), (-0.923, 0.278), (-0.905, 0.262)]
VENT_TOP = [(-1.099, 0.549), (-0.929, 0.545), (-0.830, 0.537), (-0.736, 0.522), (-0.640, 0.499), (-0.562, 0.468), (-0.500, 0.425), (-0.462, 0.370), (-0.446, 0.300), (-0.442, 0.190)]  # its shining black edge, from the tip outwards and down
VENT = [(-1.030, 0.527), (-0.925, 0.525), (-0.823, 0.517), (-0.735, 0.503), (-0.650, 0.481), (-0.580, 0.449), (-0.530, 0.402), (-0.512, 0.350), (-0.508, 0.316), (-0.620, 0.318), (-0.739, 0.334), (-0.820, 0.356), (-0.880, 0.386), (-0.966, 0.454)]
BLADE_TOP = [(-1.050, 0.522), (-0.976, 0.447), (-0.888, 0.374), (-0.824, 0.342), (-0.741, 0.320), (-0.620, 0.303), (-0.490, 0.298), (-0.458, 0.280)]  # the painted fin under it
SPLITTER = [(-0.386, 0.236), (-0.560, 0.246), (-0.750, 0.250), (-0.905, 0.257), (-0.960, 0.270), (-1.034, 0.294), (-1.090, 0.299), (AHEAD, 0.300)]
SPLITTER_LOW = [(AHEAD, 0.283), (-1.100, 0.281), (-1.055, 0.272), (-0.982, 0.228), (-0.920, 0.215), (-0.819, 0.208), (-0.600, 0.198), (-0.386, 0.196)]


def net(place, outline, wide, high, stuff="black plastic"):
    """Flat six-cornered cells, `wide` from one to the next but one and `high`, wherever `outline` leaves room. `place`: a surface that takes (a, v)."""
    outline = np.asarray(outline)
    low, top = outline.min(0) - (wide, high), outline.max(0) + (wide, high)
    flat, side = 0.36 * wide, 0.14 * wide
    lines = []
    for row in range(int((top[1] - low[1]) / high) + 1):
        for column in range(int((top[0] - low[0]) / (wide / 2)) + 1):
            x, z = low[0] + column * wide / 2, low[1] + row * high + (column % 2) * high / 2
            lines += [[(x - flat / 2, z), (x + flat / 2, z)], [(x + flat / 2, z), (x + flat / 2 + side, z + high / 2)], [(x + flat / 2, z), (x + flat / 2 + side, z - high / 2)]]
    lines = np.array(lines)
    for line in lines[inside(lines.reshape(-1, 2), outline).reshape(-1, 2).all(1)]:
        sweep("grille net", stuff, place(line), [(-0.0014, -0.007), (0.0014, -0.007), (0.0024, 0.009), (-0.0024, 0.009)], FORE)


def opening(name, line, back, wide, high, mirror):
    """A dark hole with a net in it, `back` behind the skin."""
    line = np.asarray(line)
    panel(name, "dark", nose(), grown(line, 0.006), FORE, sunk=back + 0.030, deep=0.04, cell=0.04, mirror=mirror)
    net(nose(back), grown(line, 0.010), wide, high)
    if mirror:
        net(nose(back), grown(line[::-1] * (-1, 1), 0.010), wide, high)


def openings():
    mouth = rounded(whole([(AHEAD, BAR_LOW), *PILLAR_IN, (AHEAD, 0.300)]), 0.004, 0.02)
    opening("mouth", mouth, 0.026, 0.100, 0.026, False)
    gap = rounded(whole([(AHEAD, 0.522), *BEAK[-2::-1], (-1.083, 0.628), (-1.168, 0.563), (-1.194, BAR_TOP), (AHEAD, 0.516)]), 0.004, 0.02)
    opening("gap under the beak", gap, 0.030, 0.100, 0.026, False)
    vent = rounded(ahead(VENT), 0.006, 0.02)
    opening("side vent", vent, 0.020, 0.108, 0.030, True)
    edge = rounded(ahead([*VENT_TOP, (-0.480, 0.190), (-0.485, 0.292), *BLADE_TOP[-3::-1]]), 0.003, 0.02)
    panel("vent edge", "gloss black", nose(), grown(edge, -0.001), FORE, [vent], roll=0.002, deep=0.045, sunk=0.006, cell=0.014, mirror=True)


def blades():
    fin = rounded(ahead([(-1.090, 0.540), *BLADE_TOP, (-0.458, 0.262), (-0.560, 0.256), (-0.750, 0.258), (-0.905, 0.266), *PILLAR_OUT[-3:2:-1], (-1.118, 0.548)]), 0.003, 0.02)
    panel("vent fin", "paint", nose(-0.004), grown(fin, -0.001), FORE, roll=0.004, deep=0.04, cell=0.012, mirror=True)
    silver = rounded(whole([*SPLITTER_LOW, *SPLITTER]), 0.005, 0.02)
    panel("splitter", "splitter silver", nose(-0.016), silver, FORE, roll=0.006, deep=0.05, cell=0.012)
    skirt = [(AHEAD, 0.292), (-1.050, 0.284), (-0.970, 0.236), (-0.800, 0.216), (-0.600, 0.206), (-0.440, 0.204), (-0.450, 0.176), (-0.700, 0.172), (-0.900, 0.178), (-1.100, 0.190), (AHEAD, 0.194)]
    panel("skirt", "black plastic", nose(0.012), rounded(whole(skirt), 0.004, 0.02), FORE, deep=0.05, cell=0.02)
    a = np.linspace(AHEAD + 1.052, -AHEAD - 1.052, 60)  # a thin shining lip under the slot
    sweep("skirt lip", "gloss black", nose(-0.012)(np.column_stack([a, np.full(60, 0.238)])), [(-0.012, -0.005), (0.012, -0.004), (0.012, 0.004), (-0.012, 0.005)], (0, 0, 1))


def wide_grille():
    openings()
    blades()
    front = float(nose()(np.array([(0.0, 0.42)]))[0, 1])
    box("plate bar", "black plastic", (-0.270, front - 0.002, 0.420), (0.270, front + 0.020, 0.496), 0.006)
    box("number plate", "plate", (-0.186, front - 0.020, 0.360), (0.186, front - 0.014, 0.494), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.015, 0.356), (0.190, front - 0.001, 0.498), 0.004)
