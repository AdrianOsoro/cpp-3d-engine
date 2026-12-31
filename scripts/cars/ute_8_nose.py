"""The front of the rounder ute: wings, bonnet, bumper, the grille in its bright frame, lamps."""
import numpy as np

from cab import LEFT, wheel_house
from panels import box, circle, grown, panel, rounded, smooth, sweep, turned
from ute_8_lamp import BELOW, REAR, SEAM, lamps
from ute_8_skin import EDGE, GAP, SKIN, WING_TOP, bonnet, nose, side, u_at, wing

across, round_nose, AHEAD = SKIN.across, SKIN.round_nose, SKIN.ahead
FORE = (0, -1, 0)
ARCH = [(0.420, 0.50), (0.405, 0.56), (0.345, 0.71), (0.225, 0.845), (0.065, 0.905), (-0.105, 0.905), (-0.275, 0.868), (-0.350, 0.838), (-0.417, 0.765)]
ROUND = smooth(ARCH)  # over the wheel
CORNER = [(-0.335, 0.851), (-0.385, 0.898), (-0.420, 0.927), (-0.455, 0.954)]  # the seam between wing and bumper, from the arch up to the lamp
OVER_WING = [p for p in ROUND if p[0] > CORNER[0][0] + 0.008]
DOOR = [(0.527, 0.505), (0.500, 0.62), (0.460, 0.85), (0.424, 1.06), (0.424, 1.318)]  # the front door's fore edge
FRAME = [(0.355, 1.150), (0.412, 1.160), (0.455, 1.110), (0.500, 1.040), (0.578, 0.915), (0.580, 0.840), (0.545, 0.755), (0.478, 0.690), (0.415, 0.690), (0.335, 0.722)]  # the bright frame, half of it, (x, z)
HOLE = [(0.395, 1.100), (0.422, 1.080), (0.525, 0.900), (0.528, 0.868), (0.470, 0.768), (0.432, 0.748), (0.330, 0.748)]


def both(half):
    return [*half, *[(-x, z) for x, z in half[::-1]]]


def wings():
    upper = [(u, float(WING_TOP(u))) for u in np.linspace(0.245, -0.340, 28)]
    line = rounded([*DOOR, (0.405, 1.395), (0.30, 1.412), *upper, *REAR, *CORNER[::-1], *OVER_WING[::-1]], [0.02, 0.3, 0.5, 0.3, 0.04, 0.03, 0.02, 0.02, *[0.4] * 26, 0.006, 0.03, 0.1, 0.1, 0.1, 0.006, 0.1, 0.1, 0.1, 0.006, *[0.0] * (len(OVER_WING) - 1), 0.02])
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, deep=0.05, cell=0.016, mirror=True)
    wheel_house(side, ROUND, (-0.02, 0.42))


def hood():
    half = EDGE[:, :2]
    back = [(x, 0.020 + 0.225 * (x / 0.754) ** 2) for x in np.linspace(0, 0.754, 16)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2:0:-1]], *[(-x, y) for x, y in back[:0:-1]]])
    line = rounded(line, 0.012, 0.02)
    panel("bonnet", "paint", bonnet, grown(line, -GAP), (0, -0.2, 1), deep=0.035, cell=0.018)


FOG = [(0.800, 0.888), (0.842, 0.888), (0.866, 0.680), (0.838, 0.606), (0.728, 0.600), (0.700, 0.660), (0.735, 0.697), (0.798, 0.700)]
SLOT = [(0.250, 0.700), (0.275, 0.695), (0.430, 0.604), (0.405, 0.588)]


def bumper():
    s = lambda u: u - AHEAD  # noqa: E731
    half = [(s(-0.500), 0.440), (s(-0.502), 0.56), (s(-0.460), 0.690), (s(-0.417), 0.765), (s(-0.380), 0.813), *[(s(u), z) for u, z in CORNER], (s(SEAM[0]), SEAM[1]), *[(s(u), z) for u, z in BELOW], *round_nose([(0.556, 0.958)]), *round_nose(FRAME[4:]), *round_nose([(0.30, 0.722)])]
    low = round_nose([(0.70, 0.448), (0.45, 0.455), (0.30, 0.500)])
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]], *[(-a, z) for a, z in low], *low[::-1]], [0.03, 0.13, 0.13, 0.1, 0.1, 0.006, 0.1, 0.1, 0.1, 0.006, 0.1, 0.1, 0.1, 0.1, 0.006, 0.02, 0.05, 0.05, 0.03, 0.03, 0.05, 0.03, 0.03, 0.05, 0.03, 0.03, 0.05, 0.05, 0.02, 0.006, 0.1, 0.1, 0.1, 0.1, 0.006, 0.1, 0.1, 0.1, 0.006, 0.1, 0.1, 0.13, 0.13, 0.03, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1], 0.02)
    fog = rounded(round_nose(FOG), [0.01, 0.01, 0.05, 0.04, 0.03, 0.025, 0.02, 0.012], 0.012)
    slot = rounded(round_nose(both(SLOT)), 0.012, 0.02)
    panel("bumper", "paint", across, grown(line, -GAP), FORE, [slot, fog, fog[::-1] * (-1, 1)], cell=0.018, deep=0.03)
    panel("fog lamp frame", "gloss black", across, grown(fog, -0.001), FORE, [grown(rounded(round_nose([(0.845, 0.685), (0.828, 0.618), (0.738, 0.612), (0.720, 0.655), (0.745, 0.683)]), 0.014, 0.012), 0)], roll=0.004, deep=0.02, sunk=0.010, cell=0.015, mirror=True)
    panel("fog lamp hollow", "dark", across, grown(fog, -0.004), FORE, sunk=0.035, cell=0.03, mirror=True)
    for x in (0.785, -0.785):
        at, way = across(np.array(round_nose([(x, 0.648)])))[0], np.array([np.sign(x) * 0.45, -0.9, 0])
        turned("fog lamp", "chrome", at - way * 0.026, way, [(-0.02, 0.030), (0.006, 0.030), (0.008, 0.027), (0.002, 0.022), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.024, way, [(0.006, 0.027), (0.010, 0.016), (0.012, 0.0)], 32)
    panel("behind the slot", "dark", across, grown(slot, 0.01), FORE, sunk=0.05, cell=0.05)
    for z in (0.622, 0.650, 0.678):
        half_wide = 0.235 + (0.70 - z) * 1.55
        ribs(half_wide, z, 0.0035, 0.024, "black plastic")
    skirt = rounded(round_nose(both([(0.72, 0.470), (0.70, 0.400), (0.42, 0.385)])), 0.03)
    panel("skirt", "black plastic", across, skirt, FORE, sunk=0.030, cell=0.04)
    box("number plate", "plate", (-0.186, -0.994, 0.560), (0.186, -0.988, 0.694), 0.003)
    box("plate holder", "black plastic", (-0.190, -0.989, 0.556), (0.190, -0.950, 0.698), 0.004)


def ribs(wide, z, half, back, stuff):  # one bar across
    x = np.linspace(-wide, wide, 30)
    sweep("grille bar", stuff, nose(back)(np.column_stack([x, np.full(30, z)])), [(-half * 2.4, -half), (half * 2.4, -half), (half * 2.4, half), (-half * 2.4, half)], (0, 0, 1))


def grille():
    outer, hole = rounded(both(FRAME), [0.03, 0.025, 0.03, 0.05, 0.05, 0.05, 0.05, 0.03, 0.03, 0.05] + [0.05, 0.03, 0.03, 0.05, 0.05, 0.05, 0.05, 0.03, 0.025, 0.03], 0.02), rounded(both(HOLE), 0.02, 0.02)
    panel("bright frame", "chrome", nose(), grown(outer, -0.001), FORE, [hole], roll=0.007, deep=0.05, sunk=-0.012, cell=0.012)
    upper = rounded(both([(0.372, 1.078), (0.392, 1.066), (0.462, 0.945), (0.452, 0.936)]), 0.008, 0.02)
    lower = rounded(both([(0.440, 0.838), (0.462, 0.822), (0.425, 0.768)]), 0.008, 0.02)
    panel("grille face", "gloss black", nose(), grown(hole, 0.004), FORE, [upper, lower], roll=0.006, deep=0.035, sunk=0.008, cell=0.018)
    panel("behind the grille", "dark", nose(0.065), grown(hole, 0.01), FORE, cell=0.05)
    line = grown(rounded(both([(0.352, 1.060), (0.372, 1.050), (0.430, 0.960), (0.420, 0.950)]), 0.008, 0.02), 0)
    path = nose(0.010)(line)
    sweep("grille line", "rim silver", path, [(-0.0025, -0.003), (0.0025, -0.003), (0.0025, 0.003), (-0.0025, 0.003)], (0, -1, 0), closed=True)
    for z in (1.040, 1.005, 0.970):
        ribs(0.375 + (1.066 - z) * 0.57, z, 0.0055 if z == 1.005 else 0.004, 0.020, "gloss black")
    for z in (1.0575, 1.0225, 0.9875, 0.9525):
        ribs(0.375 + (1.066 - z) * 0.57, z, 0.0018, 0.032, "black plastic")
    for z in (0.785, 0.803, 0.821):
        ribs(0.430 + (z - 0.768) * 0.5, z, 0.003, 0.022, "black plastic")
    for x in np.arange(-0.42, 0.421, 0.028):
        for low, high in ((0.940, 1.074), (0.772, 0.834)):
            if abs(x) < 0.38 or high < 1:
                sweep("grille rib", "black plastic", nose(0.036)(np.array([(x, low), (x, (low + high) / 2), (x, high)])), [(-0.0015, -0.006), (0.0015, -0.006), (0.0015, 0.006), (-0.0015, 0.006)], (0, -1, 0))
    # A plain badge: whose car it is, it does not say.
    oval = circle((0, 0), 1, 64) * (0.098, 0.066) + (0, 1.008)
    panel("badge", "gloss black", nose(-0.012), oval, FORE, roll=0.006, deep=0.03, cell=0.02)
    sweep("badge ring", "chrome", nose(-0.014)(oval), [(-0.006, -0.004), (0.006, -0.004), (0.004, 0.005), (-0.004, 0.005)], (0, -1, 0), closed=True)


def front():
    for build in (wings, hood, bumper, grille, lamps):
        build()
