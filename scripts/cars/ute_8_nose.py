"""The front of the rounder ute: wings, bonnet, bumper, the grille in its bright frame, lamps."""
import numpy as np

from panels import box, circle, grown, panel, rounded, smooth, sweep, turned
from ute_8_skin import AHEAD, EDGE, GAP, WING_TOP, bonnet, nose, side, u_at, wing

LEFT, FORE = (1, 0, 0), (0, -1, 0)
ARCH = [(0.420, 0.50), (0.405, 0.56), (0.345, 0.71), (0.225, 0.845), (0.065, 0.905), (-0.105, 0.905), (-0.275, 0.862), (-0.405, 0.755)]
ROUND = smooth(ARCH)  # over the wheel
DOOR = [(0.527, 0.505), (0.500, 0.62), (0.460, 0.85), (0.424, 1.06), (0.424, 1.318)]  # the front door's fore edge
FRAME = [(0.355, 1.150), (0.412, 1.160), (0.455, 1.110), (0.500, 1.040), (0.578, 0.915), (0.580, 0.840), (0.545, 0.755), (0.478, 0.690), (0.415, 0.690), (0.335, 0.722)]  # the bright frame, half of it, (x, z)
HOLE = [(0.395, 1.100), (0.422, 1.080), (0.525, 0.900), (0.528, 0.868), (0.470, 0.768), (0.432, 0.748), (0.330, 0.748)]


def both(half):
    return [*half, *[(-x, z) for x, z in half[::-1]]]


def lamp_line():  # (u, z)
    inner = float(u_at(0.500))
    upper = [(u, float(WING_TOP(u)) - 0.002) for u in np.linspace(-0.315, inner, 16)]
    return rounded([*upper, (float(u_at(0.560)), 0.972), (-0.70, 0.962), (-0.480, 0.966), (-0.375, 1.062)], [0.02, *[0.3] * 14, 0.012, 0.015, 0.3, 0.03, 0.05], 0.02)


def wings():
    upper = [(u, float(WING_TOP(u))) for u in np.linspace(0.245, -0.292, 26)]
    line = rounded([*DOOR, (0.405, 1.395), (0.30, 1.412), *upper, (-0.372, 1.066), (-0.476, 0.970), *ROUND[::-1]], [0.02, 0.3, 0.5, 0.3, 0.04, 0.03, 0.02, 0.02, *[0.4] * 24, 0.006, 0.05, 0.006, 0.006, *[0.0] * (len(ROUND) - 2), 0.02])
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, deep=0.05, cell=0.016, mirror=True)
    houses(ROUND, (-0.02, 0.42))


def houses(edge, middle):
    """The dark within the arch over a wheel."""
    out = edge - np.array(middle)
    out = np.column_stack([np.zeros(len(out)), out / np.linalg.norm(out, axis=1)[:, None]])
    path = side(edge) - (0.030, 0, 0)
    into = -0.40 * np.sign(np.cross(np.gradient(path, axis=0)[len(path) // 2], out[len(path) // 2])[0])  # towards the middle of the car
    sweep("wheel house", "dark", path, [(0.0, 0.006), (0.0, 0.014), (into, 0.045), (into, 0.035)], out, mirror=True)


def hood():
    half = EDGE[:, :2]
    back = [(x, 0.020 + 0.225 * (x / 0.754) ** 2) for x in np.linspace(0, 0.754, 16)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2:0:-1]], *[(-x, y) for x, y in back[:0:-1]]])
    line = rounded(line, 0.012, 0.02)
    panel("bonnet", "paint", bonnet, grown(line, -GAP), (0, -0.2, 1), deep=0.035, cell=0.018)


def across(uv):  # the skin all round the nose: u from its middle, to both sides
    at = side(np.column_stack([np.abs(uv[:, 0]) + AHEAD, uv[:, 1]]))
    return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))])


def round_nose(points):  # (x, z) to what across() wants
    return [(float(u_at(x) - AHEAD) * (1 if x >= 0 else -1), z) for x, z in points]


FOG = [(0.800, 0.888), (0.842, 0.888), (0.866, 0.680), (0.838, 0.606), (0.728, 0.600), (0.700, 0.660), (0.735, 0.697), (0.798, 0.700)]
SLOT = [(0.250, 0.700), (0.275, 0.695), (0.430, 0.604), (0.405, 0.588)]


def bumper():
    s = lambda u: u - AHEAD  # noqa: E731
    half = [(s(-0.500), 0.440), (s(-0.502), 0.56), (s(-0.455), 0.680), (s(-0.407), 0.752), (s(-0.480), 0.963), (s(-0.70), 0.959), *round_nose([(0.562, 0.969)]), *round_nose(FRAME[4:]), *round_nose([(0.30, 0.722)])]
    low = round_nose([(0.70, 0.448), (0.45, 0.455), (0.30, 0.500)])
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]], *[(-a, z) for a, z in low], *low[::-1]], [0.03, 0.13, 0.13, 0.006, 0.006, 0.3, 0.006, 0.02, 0.05, 0.05, 0.03, 0.03, 0.05, 0.03, 0.03, 0.05, 0.03, 0.03, 0.05, 0.05, 0.02, 0.006, 0.3, 0.006, 0.006, 0.13, 0.13, 0.03, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1], 0.02)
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


def lamps():
    line = lamp_line()
    facing = (0.5, -0.8, 0)
    panel("lamp edge", "gloss black", side, grown(line, -0.001), facing, [grown(line, -0.010)], roll=0.003, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", side, grown(line, -0.006), facing, sunk=0.055, deep=0.002, cell=0.025, mirror=True)
    panel("lamp cover", "clear", side, grown(line, -0.009), facing, roll=0.001, deep=0.002, sunk=0.003, cell=0.02, mirror=True)
    inner = float(u_at(0.545))
    top = lambda u, below: (u, float(WING_TOP(u)) - 0.002 - below)  # noqa: E731
    outer, ends = np.linspace(-0.345, inner + 0.010, 14), np.linspace(-0.350, inner + 0.030, 14)
    band = [*[top(u, 0.017) for u in outer], (inner + 0.026, 0.984), (-0.70, 0.975), (-0.590, 0.976), (-0.590, 0.989), (-0.70, 0.989), (inner + 0.040, 0.998), *[top(u, 0.031) for u in ends[::-1]]]
    panel("day light", "day light", side, rounded(band, [0.005, *[0.0] * 12, 0.012, 0.010, 0.3, 0.005, 0.005, 0.3, 0.006, 0.006, *[0.0] * 12, 0.005], 0.02), facing, roll=0.002, deep=0.03, sunk=0.012, cell=0.012, mirror=True)
    foot = rounded([(-0.586, 0.976), (-0.488, 0.980), (-0.415, 1.048), (-0.440, 1.040), (-0.520, 1.022), (-0.555, 1.002), (-0.586, 0.989)], [0.005, 0.02, 0.006, 0.02, 0.03, 0.03, 0.005], 0.02)
    panel("lamp foot", "chrome", side, foot, facing, roll=0.002, deep=0.03, sunk=0.012, cell=0.012, mirror=True)
    # The main light: a square lens in a dark bowl, with bright steps to its left and right; and beyond a bright post the indicator.
    under = lambda u: 1.004 - 0.004 * np.clip((u - inner) / 0.3, 0, 1)  # noqa: E731
    field = lambda a, b, gap=0.040: rounded([(a, under(a)), (b, under(b)), top(b, gap), top((a + b) / 2, gap), top(a, gap)], [0.012, 0.012, 0.012, 0.1, 0.012], 0.015)  # noqa: E731
    panel("lamp bowl", "lamp bowl", side, field(inner + 0.050, -0.690), facing, roll=0.004, deep=0.02, sunk=0.040, cell=0.02, mirror=True)
    panel("lamp step", "dark metal", side, field(inner + 0.070, -0.745, 0.055), facing, roll=0.004, deep=0.03, sunk=0.028, cell=0.02, mirror=True)
    for a, b in ((-0.740, -0.690), (-0.683, -0.628)):
        panel("lens frame", "chrome", side, field(a, b, 0.044), facing, [grown(field(a, b, 0.044), -0.005)], roll=0.002, deep=0.03, sunk=0.020, cell=0.015, mirror=True)
        panel("lamp lens", "lens", side, grown(field(a, b, 0.044), -0.005), facing, roll=0.005, deep=0.02, sunk=0.018, cell=0.01, mirror=True)
    panel("lamp post", "chrome", side, field(-0.615, -0.590, 0.036), facing, roll=0.004, deep=0.03, sunk=0.014, cell=0.01, mirror=True)
    turn = rounded([(-0.578, 1.012), (-0.530, 1.030), (-0.450, 1.050), (-0.410, 1.066), top(-0.410, 0.036), top(-0.480, 0.036), top(-0.578, 0.036)], [0.015, 0.03, 0.03, 0.015, 0.015, 0.1, 0.015], 0.015)
    panel("indicator", "white lamp", side, turn, facing, [grown(turn, -0.007)], roll=0.002, deep=0.03, sunk=0.022, cell=0.015, mirror=True)
    panel("indicator bowl", "lamp bowl", side, grown(turn, -0.006), facing, roll=0.004, deep=0.02, sunk=0.034, cell=0.012, mirror=True)


def front():
    for build in (wings, hood, bumper, grille, lamps):
        build()
