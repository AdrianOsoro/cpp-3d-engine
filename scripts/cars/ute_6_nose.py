"""The front of the square-nosed ute: wings, bonnet, a bumper in steps, the grille with its double bar that runs on into the lamps, and those."""
import numpy as np

from badge import badge
from cab import LEFT, wheel_house
from facets import Facets
from panels import both, box, grown, panel, ring, rounded, smooth, sweep, turned
from ute_6_gill import gill, pressed_wing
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


def on_side(points):  # (x, z) on the nose to (u, v) of the skin
    return [(float(u_at(x)), z) for x, z in points]


def lamp_line():
    return rounded([*on_side(LAMP_FORE), *LAMP_TOP, *LAMP_SIDE, *LAMP_LOW, *on_side([(0.4925, 0.912), (0.4925, 1.010), (0.4745, 1.070)])], [0.006, 0.3, 0.3, 0.3, 0.3, 0.15, 0.04, 0.03, 0.15, 0.3, 0.1, 0.05, 0.1, 0.08, 0.2, 0.012, 0.004, 0.004, 0.02, 0.02], 0.02)


def wings():
    seam = [(u, float(wing_top(u))) for u in np.linspace(0.42, SEAM, 60)]
    flare = [p for p in OUT if p[0] > JOINT[0]]
    line = [*DOOR, (0.700, float(wing_top(0.7))), (0.560, float(wing_top(0.56))), *seam, *LAMP_TOP[3:], *LAMP_SIDE[:3], CREASE, JOINT, *flare[::-1], (0.700, 0.447), (0.775, 0.460)]
    radii = [0.05, 0.12, 0.4, 0.4, 0.4, 0.4, 0.2, 0.05, 0.03, 0.02, 0.02, *[0.0] * (len(seam) - 2), 0.003, 0.15, 0.04, 0.03, 0.15, 0.3, 0.02, 0.1, 0.004, *[0.0] * len(flare), 0.01, 0.01]
    panel("wing", "paint", pressed_wing, grown(rounded(line, radii), -GAP), LEFT, deep=0.05, cell=0.016, folds=pressed_wing.folds(), mirror=True)
    arch(side, IN, OUT)
    wheel_house(side, IN, (0.0, 0.42))
    gill()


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


def faces():
    """What stands out of the bumper's skin: a broad pillar on each side of the grille, the face between them set back, and below both a block as wide as they."""
    corners = {  # (x, z, millimetres)
        "out top": (0.615, 0.945, 0), "out foot": (0.608, 0.600, 0), "out block": (0.656, 0.460, 0), "out end": (0.700, 0.395, 0), "out": (0.760, 0.945, 0), "out low": (0.760, 0.395, 0),
        "pillar top": (0.603, 0.945, 16), "pillar foot": (0.596, 0.607, 16), "pillar high": (0.524, 0.945, 19), "pillar bend": (0.490, 0.847, 19), "pillar low": (0.473, 0.758, 19), "pillar end": (0.469, 0.607, 19),
        "back high": (0.506, 0.945, 4), "back bend": (0.472, 0.838, 1), "back low": (0.452, 0.757, 1), "back end": (0.450, 0.670, -2), "face": (0.0, 0.757, 1), "face top": (0.0, 0.945, -4), "face low": (0.0, 0.670, -2),
        "groove out": (0.597, 0.599, 5), "groove": (0.468, 0.599, 5), "block out": (0.595, 0.590, 20), "block top": (0.464, 0.590, 20), "block bend": (0.418, 0.527, 20), "block middle": (0.0, 0.523, 20),
        "rim top": (0.448, 0.598, 4), "rim bend": (0.408, 0.547, 4), "rim": (0.0, 0.543, 4),
        "block side": (0.643, 0.460, 15), "block foot": (0.0, 0.460, 14), "foot side": (0.650, 0.395, 2), "foot": (0.0, 0.395, 0)}
    creases = [("out top", "out foot", "out block"), ("pillar top", "pillar foot", "pillar end", "pillar low", "pillar bend", "pillar high"), ("back high", "back bend", "back low", "back end"), ("back low", "face"),
               ("groove out", "groove"), ("block side", "block out", "block top", "block bend", "block middle"), ("rim top", "rim bend", "rim"), ("block side", "block foot")]
    placed = {name: (float(SKIN.u_at(x)) - SKIN.ahead if x else -0.02, z, out) for name, (x, z, out) in corners.items()}
    return Facets(placed, creases, 0.004)


FACES = faces()


def stepped(uv):
    return SKIN.across(uv) - np.outer(FACES(np.abs(uv[:, 0]), uv[:, 1]), (0, 1, 0))


FOG = [(0.610, 0.661), (0.804, 0.667), (0.814, 0.655), (0.815, 0.603), (0.780, 0.546), (0.655, 0.539), (0.638, 0.548), (0.607, 0.610)]


def bumper():
    r = SKIN.round_nose
    s = lambda u, z: (u - SKIN.ahead, z)  # noqa: E731
    flare = [s(*p) for p in OUT[::-1] if p[0] < JOINT[0]]
    half = [*flare, s(*JOINT), s(*CREASE), *[s(*p) for p in (*LAMP_SIDE[2:], *LAMP_LOW)], *r(GRILLE[5:])]
    low = r([(0.690, 0.451), (0.626, 0.424), (0.470, 0.424), (0.457, 0.459), (0.302, 0.459), (0.288, 0.424)])  # with a notch for the tow hook
    radii = [0.02, *[0.0] * (len(flare) - 1), 0.004, 0.1, 0.02, 0.05, 0.1, 0.08, 0.2, 0.012, 0.004, 0.006, 0.05, 0.05, 0.2, 0.2]
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]], *[(-a, z) for a, z in low], *low[::-1]], [*radii, *radii[::-1], 0.1, 0.02, 0.006, 0.014, 0.014, 0.006, 0.006, 0.014, 0.014, 0.006, 0.02, 0.1], 0.02)
    fog = rounded(r(FOG), [0.012, 0.012, 0.012, 0.03, 0.03, 0.012, 0.012, 0.03], 0.012)
    slot = rounded(r(both([(0.150, 0.661), (0.4447, 0.661), (0.4447, 0.600), (0.4056, 0.548), (0.150, 0.546)])), [0.3, 0.012, 0.02, 0.012, 0.3, 0.3, 0.012, 0.02, 0.012, 0.3], 0.02)
    panel("bumper", "paint", stepped, grown(line, -GAP), FORE, [slot, fog, fog[::-1] * (-1, 1)], cell=0.010, deep=0.03, folds=[*FACES.folds(), *[((-a[0], a[1]), (-b[0], b[1])) for a, b in FACES.folds()]])
    panel("lamp hole", "gloss black", SKIN.across, grown(fog, 0.004), FORE, sunk=0.040, cell=0.03, mirror=True)
    panel("lamp hole edge", "black plastic", SKIN.across, grown(fog, -0.001), FORE, [grown(fog, -0.010)], roll=0.003, deep=0.04, sunk=0.004, cell=0.012, mirror=True)
    bracket = np.array(r([(0.635, 0.638), (0.755, 0.643), (0.768, 0.632), (0.768, 0.585), (0.748, 0.566), (0.655, 0.560)]))
    sweep("fog lamp bracket", "chrome", SKIN.across(smooth(bracket, 2)) + (0, 0.012, 0), [(-0.004, -0.006), (0.004, -0.006), (0.004, 0.004), (-0.004, 0.004)], FORE, mirror=True)
    for x in (0.728, -0.728):
        at, way = SKIN.across(np.array(r([(x, 0.602)])))[0], np.array([np.sign(x) * 0.35, -0.94, 0])
        turned("fog lamp", "chrome", at - way * 0.034, way, [(-0.02, 0.031), (0.006, 0.031), (0.008, 0.028), (0.002, 0.022), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.032, way, [(0.006, 0.028), (0.010, 0.016), (0.012, 0.0)], 32)
    panel("behind the slot", "dark", SKIN.across, grown(slot, 0.01), FORE, sunk=0.060, cell=0.05)
    lower_opening()
    skirt = rounded(r(both([(0.815, 0.470), (0.800, 0.385), (0.450, 0.360)])), 0.03)
    panel("skirt", "black plastic", SKIN.across, skirt, FORE, sunk=0.004, deep=0.03, cell=0.03)
    box("number plate", "plate", (-0.186, -0.910, 0.684), (0.186, -0.904, 0.784), 0.003)
    box("plate holder", "black plastic", (-0.194, -0.905, 0.659), (0.194, -0.850, 0.796), 0.004)


def lower_opening():
    """In the opening below the number plate: a tray with a shelf on each side, a broad block in the middle, two thin bars between. And the tow hooks below."""
    r = SKIN.round_nose
    tray = rounded(r([(0.287, 0.657), (0.436, 0.657), (0.436, 0.602), (0.402, 0.554), (0.287, 0.552)]), 0.006, 0.02)
    panel("slot tray", "black plastic", SKIN.across, tray, FORE, roll=0.004, deep=0.04, sunk=0.022, cell=0.02, mirror=True)
    for z, half, out in ((0.581, 0.0025, 0.012), (0.632, 0.0020, 0.016)):
        x = np.linspace(0.291, 0.418, 10)
        sweep("slot shelf", "black plastic", nose(out)(np.column_stack([x, np.full(10, z)])), [(-0.012, -half), (0.012, -half), (0.012, half), (-0.012, half)], (0, 0, 1), mirror=True)
    for x in (-0.323, 0.323):
        at = SKIN.across(np.array(r([(x, 0.606)])))[0]
        turned("slot screw", "black plastic", at + (0, 0.022, 0), FORE, [(-0.004, 0.0125), (0.003, 0.0120), (0.003, 0.0085), (-0.002, 0.0080), (-0.002, 0.0)], 24)
    block = rounded(np.array(r(both([(0.040, 0.655), (0.077, 0.655), (0.077, 0.549), (0.040, 0.549)]))), 0.003, 0.02)
    panel("slot block", "satin black", SKIN.across, block, FORE, roll=0.003, deep=0.04, sunk=0.026, cell=0.03)
    for z in (0.592, 0.634):
        bar(0.28, z, 0.0035, 0.040, "black plastic")
    for x in (0.215, 0.255):
        sweep("slot post", "black plastic", nose(0.030)(np.array([(x, 0.549), (x, 0.60), (x, 0.657)])), [(-0.0035, -0.010), (0.0035, -0.010), (0.0035, 0.010), (-0.0035, 0.010)], FORE, mirror=True)
    notch = rounded(r([(0.292, 0.462), (0.466, 0.462), (0.474, 0.414), (0.456, 0.392), (0.304, 0.392), (0.284, 0.414)]), 0.012, 0.01)
    panel("tow notch", "black plastic", SKIN.across, notch, FORE, [grown(notch, -0.009)], roll=0.003, deep=0.02, sunk=-0.003, cell=0.012, mirror=True)
    panel("tow hollow", "hollow", SKIN.across, grown(notch, -0.007), FORE, sunk=0.0015, cell=0.03, mirror=True)
    t = np.linspace(0, np.pi, 20)
    hook = np.column_stack([0.379 + 0.040 * np.cos(t), np.full(20, float(nose()(np.array([(0.379, 0.43)]))[0, 1]) - 0.004), 0.440 - 0.026 * np.sin(t)])
    sweep("tow hook", "dark metal", hook, ring(0.008, 14), FORE, mirror=True)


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
    x = np.linspace(-0.44, 0.44, 24)  # hides the folded edge of the bonnet
    sweep("grille top", "dark", nose(0.022)(np.column_stack([x, 1.1030 - 0.008 * (x / 0.44) ** 2])), [(-0.001, -0.013), (0.001, -0.013), (0.001, 0.013), (-0.001, 0.013)], FORE)
    # Fine bars, and between them black tabs with broad feet, each row set off against the last.
    for row, z in enumerate((0.788, 0.808, 0.828, 0.848, 0.867, 0.887, 0.907, 1.037, 1.057, 1.0767, 1.0965)):
        wide = half_open(z) - 0.012
        bar(wide, z - 0.0095, 0.0016, 0.026, "black plastic")
        shift = 0.0 if row % 2 == (0 if row < 7 else 1) else 0.054
        for x in np.arange(-0.54 + shift, wide - 0.012, 0.108):
            if x > -wide + 0.012:
                for part, half, low, high, back in (("tab", 0.011, -0.0060, 0.0060, 0.014), ("tab's foot", 0.021, -0.0085, -0.0065, 0.020)):
                    brick = nose(back)(np.column_stack([np.linspace(x - half, x + half, 3), np.full(3, z)]))
                    sweep(part, "grille tab", brick, [(-0.006, low), (0.006, low), (0.0045, high), (-0.006, high)], (0, 0, 1))
    double_bar()


def double_bar():
    """One broad chrome ring that runs from lamp to lamp behind the badge; at its ends it opens into two windows with a net."""
    outer = both([(0.200, 1.0150), (0.500, 1.0160), (0.600, 1.0270), (0.672, 1.0290), (0.700, 1.0020), (0.700, 0.9530), (0.678, 0.9235), (0.600, 0.9205), (0.500, 0.9265), (0.200, 0.9277)])
    turns = [0.3, 0.2, 0.2, 0.012, 0.016, 0.016, 0.012, 0.2, 0.2, 0.3]
    chrome = rounded(outer, [*turns, *turns[::-1]], 0.015)
    gap = both([(0.200, 0.9940), (0.505, 0.9940), (0.524, 1.0095), (0.653, 1.0105), (0.665, 0.9985), (0.665, 0.9660), (0.653, 0.9535), (0.524, 0.9520), (0.505, 0.9575), (0.200, 0.9575)])
    turns = [0.3, 0.006, 0.006, 0.006, 0.006, 0.006, 0.006, 0.006, 0.006, 0.3]
    window = rounded(gap, [*turns, *turns[::-1]], 0.012)
    panel("bar's bed", "gloss black", nose(-0.004), grown(chrome, 0.017), FORE, roll=0.008, deep=0.05, cell=0.02)
    panel("double bar", "chrome", nose(-0.016), chrome, FORE, [window], roll=0.0045, deep=0.022, cell=0.010)
    panel("within the bar", "satin black", nose(-0.0125), grown(window, 0.001), FORE, roll=0.0005, deep=0.004, cell=0.02)
    for z in (0.967, 0.976, 0.985):
        bar(0.500, z, 0.0012, -0.0135, "black plastic")
    for row, z in enumerate((0.9605, 0.9680, 0.9755, 0.9830, 0.9905, 0.9980, 1.0050)):
        for x in np.arange(0.531 + 0.0145 * (row % 2), 0.657, 0.029):
            sweep("bar's tab", "grille tab", nose(-0.0150)(np.column_stack([np.linspace(x - 0.0065, x + 0.0065, 3), np.full(3, z)])), [(-0.003, -0.0022), (0.003, -0.0022), (0.0022, 0.0022), (-0.003, 0.0022)], (0, 0, 1), mirror=True)
    badge(nose(-0.036), (0, 0.977), (0.1430, 0.0665), (0.1310, 0.0560), (0.006, 0.004), deep=0.045, roll=0.010, stuff="chrome")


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
    amber = rounded(s([(0.522, 1.0575), (0.585, 1.0590), (0.598, 1.0800), (0.529, 1.0835)]), 0.004, 0.012)
    panel("indicator glow", "amber", side, amber, facing, roll=0.003, deep=0.004, sunk=0.022, cell=0.012, mirror=True)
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
