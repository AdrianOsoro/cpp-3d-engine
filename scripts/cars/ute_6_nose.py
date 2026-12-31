"""The front of the square-nosed ute: wings, bonnet, a bumper in steps, the grille with its double bar that runs on into the lamps, and those."""
import numpy as np

from cab import LEFT, wheel_house
from panels import box, circle, grown, panel, rounded, smooth, sweep, turned
from s70_skin import table
from ute_6_skin import EDGE, GAP, LAMP_FORE, LAMP_TOP, SEAM, SKIN, bonnet, nose, side, u_at, wing, wing_top

FORE = (0, -1, 0)
DOOR = [(0.775, 0.512), (0.702, 0.605), (0.679, 0.747), (0.669, 0.878), (0.664, 1.007), (0.670, 1.135), (0.691, 1.225), (0.729, 1.340)]  # the front door's fore edge
ARCH = [(0.483, 0.447), (0.470, 0.600), (0.421, 0.712), (0.344, 0.802), (0.244, 0.872), (0.120, 0.912), (-0.002, 0.923), (-0.110, 0.914), (-0.205, 0.890), (-0.304, 0.828), (-0.378, 0.735), (-0.432, 0.612), (-0.466, 0.455)]
FLARE = [(0.556, 0.447), (0.532, 0.603), (0.470, 0.750), (0.369, 0.868), (0.243, 0.944), (0.120, 0.979), (-0.003, 0.988), (-0.125, 0.976), (-0.245, 0.937), (-0.343, 0.874), (-0.412, 0.785), (-0.474, 0.657), (-0.502, 0.555), (-0.512, 0.455)]
IN, OUT = smooth(ARCH), smooth(FLARE)  # the arch over the wheel, its inner and its outer edge
JOINT = (-0.350, 0.868)  # there the line between wing and bumper meets the arch
GRILLE = [(0.150, 1.121), (0.420, 1.113), (0.455, 1.103), (0.472, 1.070), (0.490, 1.010), (0.490, 0.912), (0.452, 0.839), (0.420, 0.806), (0.319, 0.777), (0.150, 0.770)]  # half of its opening, (x, z)
# The lamps' outer edge stands upright on the car: as far back at its top as at its foot. As the nose narrows upwards, only (u, z) on the skin can say that.
LAMP_SIDE = [(-0.516, 1.045), (-0.519, 0.985), (-0.527, 0.931), (-0.546, 0.897), (-0.585, 0.858), (-0.632, 0.834)]
LAMP_LOW = [(-0.674, 0.827), (-0.888, 0.819), (-0.876, 0.912)]
CREASE = (-0.462, 0.908)  # the line between wing and bumper, between lamp and arch


def both(half):
    return [*half, *[(-x, z) for x, z in half[::-1]]]


def on_side(points):  # (x, z) on the nose to (u, v) of the skin
    return [(float(u_at(x)), z) for x, z in points]


def lamp_line():
    return rounded([*on_side(LAMP_FORE), *LAMP_TOP, *LAMP_SIDE, *LAMP_LOW, *on_side([(0.4925, 0.912), (0.4925, 1.010), (0.4745, 1.070)])], [0.006, 0.3, 0.3, 0.3, 0.3, 0.15, 0.04, 0.03, 0.15, 0.3, 0.1, 0.05, 0.1, 0.08, 0.2, 0.012, 0.004, 0.004, 0.02, 0.02], 0.02)


def wings():
    seam = [(u, float(wing_top(u))) for u in np.linspace(0.42, SEAM, 60)]
    flare = [p for p in OUT if p[0] > JOINT[0]]
    line = [*DOOR, (0.700, float(wing_top(0.7))), (0.560, float(wing_top(0.56))), *seam, *LAMP_TOP[3:], *LAMP_SIDE[:3], CREASE, JOINT, *flare[::-1], (0.700, 0.447), (0.775, 0.460)]
    radii = [0.05, 0.12, 0.4, 0.4, 0.4, 0.4, 0.2, 0.05, 0.03, 0.02, 0.02, *[0.0] * (len(seam) - 2), 0.003, 0.15, 0.04, 0.03, 0.15, 0.3, 0.02, 0.1, 0.004, *[0.0] * len(flare), 0.01, 0.01]
    panel("wing", "paint", wing, grown(rounded(line, radii), -GAP), LEFT, deep=0.05, cell=0.016, mirror=True)
    arch(side, IN, OUT)
    wheel_house(side, IN, (0.0, 0.42))
    # A black gill behind the wheel, bright along its fore edge.
    gill = rounded([(0.463, 1.050), (0.480, 1.098), (0.528, 1.108), (0.592, 1.104), (0.596, 0.900), (0.552, 0.900), (0.459, 0.998)], [0.02, 0.012, 0.02, 0.010, 0.012, 0.012, 0.03], 0.015)
    panel("gill", "gloss black", side, gill, LEFT, roll=0.004, deep=0.01, sunk=-0.006, cell=0.012, mirror=True)
    for z in np.linspace(0.945, 1.075, 6):
        sweep("gill rib", "black plastic", side(np.array([(0.548, z - 0.012), (0.568, z), (0.588, z + 0.010)])) + (0.007, 0, 0), [(-0.003, -0.004), (0.003, -0.004), (0.003, 0.004), (-0.003, 0.004)], LEFT, mirror=True)
    edge = smooth([(0.586, 1.102), (0.528, 1.104), (0.486, 1.092), (0.468, 1.050), (0.465, 1.000), (0.552, 0.905), (0.590, 0.905)], 2)
    sweep("gill edge", "chrome", side(edge) + (0.008, 0, 0), [(-0.005, -0.003), (0.005, -0.003), (0.004, 0.003), (-0.004, 0.003)], LEFT, mirror=True)


def arch(skin, inner, outer):
    """A black strip over a wheel, thicker than the panel it lies on."""
    line = np.concatenate([inner, outer[::-1]])
    panel("arch", "black plastic", skin, rounded(line, 0.0, 0.03), LEFT, roll=0.006, deep=0.03, sunk=-0.013, cell=0.014, mirror=True)


def hood():
    half = EDGE[:, :2]
    foot = half[0]
    back = [(x, 0.268 + (foot[1] - 0.268) * (x / foot[0]) ** 2) for x in np.linspace(0, foot[0], 20)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2:0:-1]], *[(-x, y) for x, y in back[:0:-1]]])
    panel("bonnet", "paint", bonnet, grown(rounded(line, 0.010, 0.02), -GAP), (0, -0.2, 1), deep=0.035, cell=0.016)


STEP = table([(0.40, 0.640), (0.42, 0.626), (0.467, 0.598), (0.565, 0.552), (0.610, 0.552), (0.754, 0.560), (0.820, 0.586), (0.92, 0.602)], 0.012)  # x at z: where the bumper's broad middle stands out


def stepped(uv):  # the skin of the nose, its middle further out than its corners
    at, wide = SKIN.across(uv), np.abs(uv[:, 0])
    ends = SKIN.u_at(STEP(uv[:, 1])) - SKIN.ahead
    t = np.clip((wide - ends) / 0.040 + 0.5, 0, 1)
    return at - np.stack([np.zeros(len(at)), 0.016 * (1 - t * t * (3 - 2 * t)), np.zeros(len(at))], 1)


FOG = [(0.610, 0.661), (0.804, 0.667), (0.814, 0.655), (0.815, 0.603), (0.780, 0.546), (0.655, 0.539), (0.638, 0.548), (0.607, 0.610)]


def bumper():
    r = SKIN.round_nose
    s = lambda u, z: (u - SKIN.ahead, z)  # noqa: E731
    flare = [s(*p) for p in OUT[::-1] if p[0] < JOINT[0]]
    half = [*flare, s(*JOINT), s(*CREASE), *[s(*p) for p in (*LAMP_SIDE[2:], *LAMP_LOW)], *r(GRILLE[5:])]
    low = r([(0.690, 0.451), (0.626, 0.424), (0.450, 0.424), (0.395, 0.448)])
    radii = [0.02, *[0.0] * (len(flare) - 1), 0.004, 0.1, 0.02, 0.05, 0.1, 0.08, 0.2, 0.012, 0.004, 0.006, 0.05, 0.05, 0.2, 0.2]
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]], *[(-a, z) for a, z in low], *low[::-1]], [*radii, *radii[::-1], 0.1, 0.02, 0.02, 0.03, 0.03, 0.02, 0.02, 0.1], 0.02)
    fog = rounded(r(FOG), [0.012, 0.012, 0.012, 0.03, 0.03, 0.012, 0.012, 0.03], 0.012)
    slot = rounded(r(both([(0.150, 0.664), (0.408, 0.660), (0.422, 0.600), (0.396, 0.555), (0.150, 0.566)])), [0.3, 0.012, 0.02, 0.012, 0.3, 0.3, 0.012, 0.02, 0.012, 0.3], 0.02)
    panel("bumper", "paint", stepped, grown(line, -GAP), FORE, [slot, fog, fog[::-1] * (-1, 1)], cell=0.009, deep=0.03)
    panel("lamp hole", "gloss black", SKIN.across, grown(fog, 0.004), FORE, sunk=0.040, cell=0.03, mirror=True)
    panel("lamp hole edge", "black plastic", SKIN.across, grown(fog, -0.001), FORE, [grown(fog, -0.010)], roll=0.003, deep=0.04, sunk=0.004, cell=0.012, mirror=True)
    bracket = np.array(r([(0.635, 0.638), (0.755, 0.643), (0.768, 0.632), (0.768, 0.585), (0.748, 0.566), (0.655, 0.560)]))
    sweep("fog lamp bracket", "chrome", SKIN.across(smooth(bracket, 2)) + (0, 0.012, 0), [(-0.004, -0.006), (0.004, -0.006), (0.004, 0.004), (-0.004, 0.004)], FORE, mirror=True)
    for x in (0.728, -0.728):
        at, way = SKIN.across(np.array(r([(x, 0.602)])))[0], np.array([np.sign(x) * 0.35, -0.94, 0])
        turned("fog lamp", "chrome", at - way * 0.034, way, [(-0.02, 0.031), (0.006, 0.031), (0.008, 0.028), (0.002, 0.022), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.032, way, [(0.006, 0.028), (0.010, 0.016), (0.012, 0.0)], 32)
    panel("behind the slot", "dark", SKIN.across, grown(slot, 0.01), FORE, sunk=0.060, cell=0.05)
    for z in (0.585, 0.605, 0.625, 0.645):
        bar(0.405, z, 0.0035, 0.030, "black plastic")
    for x in (0.31, 0.375):
        sweep("slot post", "black plastic", nose(0.022)(np.array([(x, 0.560), (x, 0.61), (x, 0.662)])), [(-0.004, -0.006), (0.004, -0.006), (0.004, 0.006), (-0.004, 0.006)], FORE, mirror=True)
    skirt = rounded(r(both([(0.815, 0.470), (0.800, 0.385), (0.450, 0.360)])), 0.03)
    panel("skirt", "black plastic", SKIN.across, skirt, FORE, sunk=0.004, deep=0.03, cell=0.03)
    box("number plate", "plate", (-0.186, -0.906, 0.655), (0.186, -0.900, 0.765), 0.003)
    box("plate holder", "black plastic", (-0.190, -0.901, 0.651), (0.190, -0.860, 0.769), 0.004)


def bar(wide, z, half, back, stuff, middle=0.0):  # one bar across, or one on each side
    x = np.linspace(middle, wide, 16) if middle else np.linspace(-wide, wide, 30)
    sweep("grille bar", stuff, nose(back)(np.column_stack([x, np.full(len(x), z)])), [(-half * 2.4, -half), (half * 2.4, -half), (half * 2.4, half), (-half * 2.4, half)], (0, 0, 1), mirror=bool(middle))


def half_open(z):  # half the width of the grille at this height
    side_ = np.array(GRILLE[3:9])[::-1]
    return float(np.interp(z, side_[:, 1], side_[:, 0]))


def grille():
    hole = rounded(both(GRILLE), [0.3, 0.05, 0.02, 0.05, 0.03, 0.03, 0.05, 0.05, 0.2, 0.3, 0.3, 0.2, 0.05, 0.05, 0.03, 0.03, 0.05, 0.02, 0.05, 0.3], 0.02)
    panel("grille frame", "gloss black", nose(), grown(hole, -0.001), FORE, [grown(hole, -0.016)], roll=0.005, deep=0.05, sunk=0.002, cell=0.014)
    panel("behind the grille", "dark", nose(0.070), hole, FORE, cell=0.05)
    # Fine bars with small bright bricks, each row set off against the last.
    for row, z in enumerate([*np.arange(0.789, 0.914, 0.0158), *np.arange(1.030, 1.100, 0.0158)]):
        wide = half_open(z) - 0.012
        bar(wide, z, 0.0022, 0.026, "black plastic")
        for x in np.arange(-0.468 + 0.0432 * (row % 2) + 0.0216 * (row // 2 % 2), wide - 0.015, 0.0864):
            if x > -wide + 0.015:
                brick = nose(0.016)(np.column_stack([np.linspace(x - 0.011, x + 0.011, 3), np.full(3, z + 0.0015)]))
                sweep("grille brick", "rim silver", brick, [(-0.006, -0.0036), (0.006, -0.0036), (0.004, 0.0036), (-0.006, 0.0036)], (0, 0, 1))
    # The double bar: one bright ring as wide as the car, on a black bed.
    ring_ = lambda x, low, high, r: rounded([(x, low), (x, high), (0.2, high), (-0.2, high), (-x, high), (-x, low), (-0.2, low), (0.2, low)], [r, r, 0, 0, r, r, 0, 0], 0.02)  # noqa: E731
    panel("bar's bed", "gloss black", nose(-0.004), ring_(0.700, 0.909, 1.032, 0.036), FORE, roll=0.010, deep=0.05, cell=0.02)
    panel("double bar", "chrome", nose(-0.014), ring_(0.672, 0.921, 1.017, 0.028), FORE, [ring_(0.647, 0.9455, 0.9925, 0.013)], roll=0.006, deep=0.03, cell=0.012)
    for z in (0.953, 0.961, 0.969, 0.977, 0.985):
        bar(0.450, z, 0.0018, -0.010, "black plastic")
    panel("bar's end", "black plastic", nose(-0.012), rounded([(0.462, 0.950), (0.639, 0.950), (0.639, 0.988), (0.470, 0.988)], 0.010), FORE, roll=0.003, deep=0.01, cell=0.02, mirror=True)
    for row, z in enumerate((0.9565, 0.9690, 0.9815)):
        for x in np.arange(0.482 + 0.017 * (row % 2), 0.628, 0.034):
            sweep("bar's brick", "satin", nose(-0.0155)(np.column_stack([np.linspace(x - 0.009, x + 0.009, 3), np.full(3, z)])), [(-0.003, -0.003), (0.003, -0.003), (0.003, 0.003), (-0.003, 0.003)], (0, 0, 1), mirror=True)
    # A plain badge: whose car it is, it does not say.
    oval = circle((0, 0), 1, 72) * (0.140, 0.062) + (0, 0.969)
    panel("badge", "gloss black", nose(-0.034), oval, FORE, roll=0.008, deep=0.04, cell=0.02)
    sweep("badge ring", "chrome", nose(-0.036)(circle((0, 0), 1, 72) * (0.131, 0.054) + (0, 0.969)), [(-0.009, -0.005), (0.009, -0.005), (0.006, 0.006), (-0.006, 0.006)], FORE, closed=True)


def lamps():
    line, facing = lamp_line(), (0.5, -0.8, 0)
    panel("lamp edge", "gloss black", side, grown(line, -0.001), facing, [grown(line, -0.011)], roll=0.003, deep=0.05, sunk=0.001, cell=0.018, mirror=True)
    panel("lamp ground", "gloss black", side, grown(line, -0.006), facing, sunk=0.060, deep=0.002, cell=0.025, mirror=True)
    panel("lamp cover", "clear", side, grown(line, -0.010), facing, roll=0.001, deep=0.002, sunk=0.003, cell=0.018, mirror=True)
    s = lambda points: np.array(on_side(points))  # noqa: E731
    # The light for the day: a C that follows the lamp's outer edge.
    outer = [(-0.985, 1.086), (-0.825, 1.097), (-0.685, 1.101), (-0.608, 1.091), (-0.571, 1.078), (-0.557, 1.056), (-0.560, 0.993), (-0.571, 0.935), (-0.587, 0.902), (-0.629, 0.857), (-0.658, 0.845), (-0.753, 0.838), (-0.863, 0.833)]
    inner = [(-0.863, 0.842), (-0.753, 0.848), (-0.664, 0.856), (-0.640, 0.868), (-0.603, 0.909), (-0.588, 0.940), (-0.577, 0.995), (-0.574, 1.050), (-0.583, 1.066), (-0.616, 1.080), (-0.690, 1.089), (-0.825, 1.085), (-0.985, 1.075)]
    c = rounded([*outer, *inner], [0.004, 0.3, 0.3, 0.05, 0.03, 0.03, 0.3, 0.05, 0.05, 0.05, 0.05, 0.3, 0.004, 0.004, 0.3, 0.05, 0.03, 0.05, 0.05, 0.3, 0.02, 0.02, 0.04, 0.3, 0.3, 0.004], 0.015)
    panel("day light", "day light", side, c, facing, roll=0.002, deep=0.03, sunk=0.010, cell=0.010, mirror=True)
    turn = rounded(s([(0.510, 1.052), (0.640, 1.056), (0.660, 1.078), (0.520, 1.089)]), 0.006, 0.015)
    panel("indicator", "white lamp", side, turn, facing, [grown(turn, -0.006)], roll=0.002, deep=0.03, sunk=0.014, cell=0.012, mirror=True)
    panel("indicator bowl", "lamp bowl", side, grown(turn, -0.005), facing, roll=0.004, deep=0.02, sunk=0.028, cell=0.012, mirror=True)
    # Three lenses one above the other in a bright bowl, and a bright shelf below.
    for low, high in ((0.872, 0.928), (0.935, 0.991), (0.998, 1.054)):
        cell = rounded([(-0.716, low), (-0.634, low), (-0.634, high), (-0.716, high)], 0.008, 0.012)
        panel("lens frame", "chrome", side, cell, facing, [grown(cell, -0.006)], roll=0.002, deep=0.03, sunk=0.018, cell=0.012, mirror=True)
        panel("lens bowl", "lamp bowl", side, grown(cell, -0.006), facing, roll=0.006, deep=0.02, sunk=0.034, cell=0.010, mirror=True)
        way = np.array(facing) / np.linalg.norm(facing)
        ball = side((cell.min(0) + cell.max(0))[None] / 2)[0] - way * 0.036
        turned("lens ring", "chrome", ball, way, [(0.0, 0.0245), (0.010, 0.0245), (0.011, 0.0225), (0.006, 0.0215)], 40, mirror=True)
        turned("lamp lens", "lens", ball, way, [(0.004, 0.0215), (0.011, 0.0185), (0.016, 0.0125), (0.0185, 0.006), (0.019, 0.0)], 40, mirror=True)
    shelf = rounded(s([(0.625, 0.853), (0.700, 0.862), (0.700, 0.903), (0.632, 0.903)]), 0.010, 0.012)
    panel("lamp bowl", "lamp bowl", side, shelf, facing, roll=0.006, deep=0.03, sunk=0.024, cell=0.012, mirror=True)


def front():
    for build in (wings, hood, bumper, grille, lamps):
        build()
