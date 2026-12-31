"""The front of the sedan: wings, bonnet, bumper, the slim grille above, the wide one below between two bright brackets, lamps."""
import numpy as np

from panels import box, circle, grown, panel, rounded, smooth, sweep, turned
from sedan_8_skin import AHEAD, BONNET_EDGE, BONNET_FRONT, BONNET_SIDE, GAP, TYRE, bonnet, nose, skin, up_to

LEFT, FORE = (1, 0, 0), (0, -1, 0)
ARCH = smooth([(-0.388, 0.215), (-0.395, 0.300), (-0.384, 0.395), (-0.345, 0.490), (-0.285, 0.580), (-0.200, 0.655), (-0.095, 0.704), (0.010, 0.716), (0.115, 0.698), (0.215, 0.648), (0.300, 0.572), (0.358, 0.480), (0.390, 0.385), (0.415, 0.300), (0.434, 0.215)], 2)  # over the front wheel, (u, v)
DOOR = [(0.500, 0.256), (0.471, 0.365), (0.445, 0.509), (0.436, 0.653), (0.438, 0.768), (0.437, 0.828), (0.448, 0.897), (0.478, 0.966)]  # the front door's fore edge
FOOT = tuple(up_to([(0.374, 0.972)])[0])  # where the post beside the windscreen stands on the wing
SEAM = [(-0.221, 0.640), (-0.317, 0.681), (-0.404, 0.720)]  # between wing and bumper
LAMP = [(-1.035, 0.628), (-1.017, 0.653), (-0.973, 0.688), (-0.927, 0.723), (-0.886, 0.758), (-0.862, 0.779), (-0.766, 0.791), (-0.682, 0.799), (-0.598, 0.802), (-0.526, 0.803), (-0.436, 0.808), (-0.347, 0.811), (-0.312, 0.806), (-0.311, 0.790), (-0.359, 0.750), (-0.404, 0.720), (-0.486, 0.703), (-0.612, 0.684), (-0.763, 0.665), (-0.917, 0.644), (-1.015, 0.627)]
SLIM_LOW = [(-0.915, 0.728), (-1.013, 0.712), (-1.099, 0.695), (-1.193, 0.678), (-1.293, 0.659), (-1.375, 0.643), (-1.414, 0.628), (-1.450, 0.606), (-1.490, 0.592), (AHEAD, 0.589)]
SLIM_TOP = [(AHEAD, 0.706), (-1.462, 0.708), (-1.320, 0.726), (-1.116, 0.750), (-0.935, 0.770), (-0.875, 0.776)]
BRACKET = [(-1.000, 0.568), (-0.911, 0.572), (-0.836, 0.568), (-0.792, 0.553), (-0.758, 0.522), (-0.708, 0.461), (-0.649, 0.388), (-0.605, 0.330), (-0.588, 0.300), (-0.592, 0.272), (-0.622, 0.257), (-0.697, 0.249), (-0.800, 0.247), (-0.920, 0.247), (-1.035, 0.247)]  # its outer line
WITHIN = [(-1.002, 0.266), (-0.829, 0.270), (-0.711, 0.273), (-0.666, 0.279), (-0.639, 0.291), (-0.638, 0.312), (-0.694, 0.392), (-0.765, 0.477), (-0.815, 0.522), (-0.844, 0.540), (-0.895, 0.553), (-0.972, 0.558)]  # and its inner one
MOUTH = [(-0.846, 0.518), (-1.000, 0.500), (-1.095, 0.497), (-1.122, 0.507), (-1.150, 0.529), (-1.184, 0.551), (-1.225, 0.561), (-1.311, 0.565), (AHEAD, 0.569)]  # the lower grille's upper edge


def ahead(points):  # from (u, v) to what nose() takes
    return [(u - AHEAD, v) for u, v in points]


def whole(half):
    """Closes an outline over the middle: `half` begins and ends there, and goes along the car's left side."""
    half = ahead(half)
    return [(0.0, half[0][1]), *half[1:-1], (0.0, half[-1][1]), *[(-a, v) for a, v in half[-2:0:-1]]]


def wings():
    top = [(0.477, 0.978), FOOT, (0.300, FOOT[1] + 0.012)]
    line = rounded([*DOOR, *top, *BONNET_SIDE, (-0.436, 0.8085), (-0.347, 0.8115), (-0.309, 0.806), (-0.309, 0.789), (-0.357, 0.749), *SEAM[::-1], *ARCH[(ARCH[:, 0] > -0.215)][:-3], (0.418, 0.256)],
                   [0.01, *[0.3] * 6, 0.005, 0.003, 0.004, 0.02, 0.01, *[0.2] * 9, 0.004, 0.2, 0.01, 0.012, 0.012, 0.2, 0.004, 0.2, 0.004, *[0.0] * (np.count_nonzero(ARCH[:, 0] > -0.215) - 3), 0.01], 0.02)
    panel("wing", "paint", skin, grown(line, -GAP), LEFT, deep=0.03, cell=0.016, mirror=True)
    houses(ARCH, (0.018, TYRE))


def houses(edge, middle):
    """The dark within the arch over a wheel."""
    out = edge - np.array(middle)
    out = np.column_stack([np.zeros(len(out)), out / np.linalg.norm(out, axis=1)[:, None]])
    path = skin(edge) - (0.022, 0, 0)
    into = -0.33 * np.sign(np.cross(np.gradient(path, axis=0)[len(path) // 2], out[len(path) // 2])[0])
    sweep("wheel house", "dark", path, [(0.0, 0.004), (0.0, 0.012), (into, 0.030), (into, 0.022)], out, mirror=True)


def hood():
    half = BONNET_EDGE[:, :2]
    back = [(x, 0.105 + 0.150 * (x / 0.767) ** 2.2) for x in np.linspace(0, 0.767, 16)[:-1]]
    line = np.array([*back, *half, *[(-x, y) for x, y in half[-2::-1]], *[(-x, y) for x, y in back[:0:-1]]])
    panel("bonnet", "paint", bonnet, grown(rounded(line, 0.008, 0.02), -GAP), (0, -0.2, 1), deep=0.03, cell=0.018)


def bumper():
    lamp = [(-0.486, 0.7015), (-0.612, 0.6825), (-0.763, 0.6635), (-0.917, 0.6425), (-1.015, 0.6250), (-1.039, 0.6265), (-1.019, 0.6545), (-0.975, 0.6895), (-0.929, 0.7245)]
    foot = [(-0.386, 0.186), (-0.530, 0.176), (-0.700, 0.172), (-0.854, 0.174), (-1.009, 0.192), (-1.099, 0.209), (-1.062, 0.229), (-1.037, 0.245)]
    point = [(-0.972, 0.5555), (-0.897, 0.5505), (-0.850, 0.5375), (-0.836, 0.519)]  # below the bracket's upper end
    arch = [(u, v) for u, v in ARCH[::-1] if u < -0.225]
    line = rounded(whole([*SLIM_LOW[::-1], *lamp[::-1], *SEAM[::-1], *arch, *foot, *BRACKET[:0:-1], *point, *MOUTH[1:]]), 0.004, 0.02)
    panel("bumper", "paint", nose(), grown(line, -GAP), FORE, cell=0.016, deep=0.025)
    strip = rounded(whole([*SLIM_TOP, (-0.867, 0.7785), *BONNET_FRONT]), 0.003, 0.02)
    panel("strip above the grille", "paint", nose(), grown(strip, -GAP), FORE, cell=0.014, deep=0.02)
    bracket = rounded(ahead([*BRACKET, *WITHIN]), [0.004, *[0.2] * 6, 0.06, 0.03, 0.03, 0.06, 0.2, 0.2, 0.2, 0.006, 0.006, 0.2, 0.2, 0.03, 0.02, 0.02, *[0.2] * 5, 0.004], 0.012)
    panel("bracket", "satin", nose(), grown(bracket, -0.0015), FORE, roll=0.004, deep=0.03, sunk=0.004, cell=0.012, mirror=True)


def slim_grille():
    line = rounded(whole([*SLIM_TOP, *SLIM_LOW]), 0.004, 0.02)
    panel("slim grille", "gloss black", nose(), grown(line, 0.001), FORE, sunk=0.012, deep=0.02, cell=0.02)
    for low, high, half in ((0.52, 0.56, 0.0022), (0.76, 0.80, 0.0016)):
        a = np.linspace(0.085, 0.600, 40)
        lower, upper = np.interp(a, *np.array(ahead(SLIM_LOW)[::-1]).T), np.interp(a, *np.array(ahead(SLIM_TOP)).T)
        for s in (1, -1):
            path = nose(0.004)(np.column_stack([s * a, lower + (upper - lower) * np.interp(a, [0.085, 0.6], [low, high])]))
            sweep("slim bar", "dark metal", path, [(-0.006, -half), (0.006, -half), (0.006, half), (-0.006, half)], (0, 0, 1))
    # A plain badge: whose car it is, it does not say.
    oval = circle((0, 0), 1, 64) * (0.066, 0.046) + (0, 0.650)
    panel("badge", "gloss black", nose(-0.006), oval, FORE, roll=0.006, deep=0.03, cell=0.02)
    sweep("badge ring", "chrome", nose(-0.009)(oval), [(-0.005, -0.003), (0.005, -0.003), (0.003, 0.004), (-0.003, 0.004)], (0, -1, 0), closed=True)


SKIRT = [(-1.095, 0.2115), (-1.200, 0.204), (-1.350, 0.198), (AHEAD, 0.196)]
SHELF = [(AHEAD, 0.286), (-1.300, 0.289), (-1.091, 0.284), (-1.010, 0.268)]


def wide_grille():
    skirt = [*SHELF, (-1.034, 0.247), (-1.058, 0.231), *SKIRT]
    panel("skirt", "black plastic", nose(), rounded(whole(skirt), 0.004, 0.02), FORE, sunk=0.006, deep=0.05, cell=0.02)
    hole = grown(rounded(whole([*MOUTH[::-1], *WITHIN[::-1], *SHELF[::-1][1:]]), 0.004, 0.02), 0.004)
    panel("behind the grille", "dark", nose(), hole, FORE, sunk=0.075, deep=0.08, cell=0.05)
    inner = np.array(WITHIN[4:11])[:, ::-1]
    rows = (0.487, 0.446, 0.404, 0.364)
    for k, v in enumerate((*rows, 0.325)):  # five flat bars to each side, bright along their lower edge
        begins = -1.079 + 0.0185 * k
        ends = float(np.interp(v - 0.004, *inner.T)) - 0.006
        slat = rounded(ahead([(begins, v - 0.0035), (ends, v - 0.0045), (ends - 0.030, v + 0.001), (begins + 0.10, v + 0.0145), (begins, v + 0.0150)]), 0.0015, 0.02)
        panel("grille slat", "slate", nose(), slat, FORE, roll=0.0015, deep=0.05, sunk=0.016, cell=0.03, mirror=True)
        a = np.linspace(begins, ends, 24) - AHEAD
        for s in (1, -1):
            sweep("slat edge", "satin", nose(0.010)(np.column_stack([s * a, np.full(24, v - 0.0065)])), [(-0.005, -0.0016), (0.005, -0.0016), (0.005, 0.0016), (-0.005, 0.0016)], (0, 0, 1))
        across = np.linspace(-(begins - AHEAD), begins - AHEAD, 40)
        for low, high, back in ((v - 0.004, v + 0.004, 0.016), (v + 0.0145, v + 0.0185, 0.022)):
            sweep("grille bar", "black plastic", nose(back)(np.column_stack([across, np.full(40, (low + high) / 2)])), [(-0.016, low - (low + high) / 2), (0.016, low - (low + high) / 2), (0.016, high - (low + high) / 2), (-0.016, high - (low + high) / 2)], (0, 0, 1))
    for a in np.arange(-0.42, 0.421, 0.07):
        sweep("grille rib", "black plastic", nose(0.036)(np.array([(a, 0.292), (a, 0.40), (a, 0.555)])), [(-0.002, -0.006), (0.002, -0.006), (0.002, 0.006), (-0.002, 0.006)], (0, -1, 0))
    ledge = rounded(ahead([(-1.010, 0.268), (-0.829, 0.271), (-0.711, 0.274), (-0.668, 0.280), (-0.641, 0.296), (-0.660, 0.309), (-1.003, 0.309)]), [0.004, 0.2, 0.2, 0.02, 0.02, 0.006, 0.004], 0.015)
    fog = rounded(ahead([(-0.900, 0.3010), (-0.875, 0.2805), (-0.770, 0.2805), (-0.728, 0.3010)]), [0.004, 0.012, 0.02, 0.004], 0.01)
    panel("fog lamp shelf", "gloss black", nose(), ledge, FORE, [fog], sunk=0.018, deep=0.04, roll=0.002, cell=0.02, mirror=True)
    for s in (1, -1):
        at = nose()(np.array([(s * (-0.785 - AHEAD), 0.294)]))[0]
        way = np.array([s * 0.35, -0.93, 0])
        turned("fog lamp", "chrome", at - way * 0.034, way, [(-0.02, 0.022), (0.006, 0.022), (0.008, 0.020), (0.002, 0.016), (0.0, 0.0)], 36)
        turned("fog lamp cover", "clear", at - way * 0.032, way, [(0.006, 0.020), (0.010, 0.012), (0.012, 0.0)], 32)
    front = float(nose()(np.array([(0.0, 0.40)]))[0, 1])
    box("number plate", "plate", (-0.186, front - 0.016, 0.352), (0.186, front - 0.010, 0.486), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.011, 0.348), (0.190, front + 0.03, 0.490), 0.004)


def lamps():
    line = rounded(LAMP, [0.006, *[0.3] * 4, 0.012, *[0.3] * 5, 0.05, 0.012, 0.012, 0.3, 0.03, *[0.3] * 4, 0.006], 0.012)
    facing = (0.6, -0.8, 0)
    panel("lamp edge", "gloss black", skin, grown(line, -0.001), facing, [grown(line, -0.007)], roll=0.0025, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", skin, grown(line, -0.004), facing, sunk=0.050, deep=0.052, cell=0.025, mirror=True)
    panel("lamp cover", "clear", skin, grown(line, -0.006), facing, roll=0.001, deep=0.002, sunk=0.003, cell=0.018, mirror=True)
    # The day light: along the foot of the lamp, and then up in a slope between its two halves.
    low = lambda u: float(np.interp(u, *np.array(LAMP[:12:-1]).T))  # noqa: E731
    top = lambda u: float(np.interp(u, *np.array(LAMP[:13]).T))  # noqa: E731
    foot = [(u, low(u) + 0.010) for u in (-1.000, -0.917, -0.840, -0.763)]
    band = [*foot, (-0.735, 0.690), (-0.665, 0.760), (-0.700, 0.760), (-0.768, 0.702), (-0.800, 0.690), (-0.872, 0.677), (-0.955, 0.664), (-0.985, 0.648)]
    panel("day light", "day light", skin, rounded(band, [0.002, 0.3, 0.3, 0.05, 0.05, 0.004, 0.004, 0.05, 0.05, 0.3, 0.01, 0.004], 0.012), facing, roll=0.002, deep=0.025, sunk=0.012, cell=0.012, mirror=True)
    beam = rounded([(-0.905, 0.692), (-0.795, 0.708), (-0.722, 0.768), (-0.850, 0.756)], 0.006, 0.012)
    panel("far light", "lamp bowl", skin, beam, facing, roll=0.004, deep=0.03, sunk=0.028, cell=0.012, mirror=True)
    for k in range(6):  # its steps
        a = -0.885 + 0.030 * k
        panel("light step", "chrome", skin, rounded([(a, 0.700 + 0.003 * k), (a + 0.004, 0.700 + 0.003 * k), (a + 0.030, 0.752), (a + 0.026, 0.752)], 0.001), facing, roll=0.001, deep=0.02, sunk=0.022, cell=0.02, mirror=True)
    field = rounded([(-0.725, 0.688), (-0.500, 0.716), (-0.462, 0.785), (-0.655, 0.777)], 0.010, 0.012)
    panel("near light", "lamp bowl", skin, field, facing, roll=0.006, deep=0.03, sunk=0.034, cell=0.012, mirror=True)
    for s in (1, -1):
        at = skin(np.array([(-0.605, 0.738)]))[0] * (s, 1, 1)
        way = np.array([s * 0.42, -0.90, 0.05])
        turned("lens frame", "chrome", at - way * 0.040, way, [(-0.02, 0.036), (0.012, 0.036), (0.014, 0.033), (0.010, 0.031)], 48)
        turned("lamp lens", "lens", at - way * 0.040, way, [(0.004, 0.032), (0.014, 0.026), (0.021, 0.014), (0.024, 0.0)], 40)
    curve = [(-0.560, 0.700), (-0.500, 0.714), (-0.466, 0.732), (-0.440, 0.765), (-0.405, 0.784), (-0.330, 0.797), (-0.330, 0.803), (-0.415, 0.793), (-0.458, 0.772), (-0.484, 0.740), (-0.512, 0.724), (-0.562, 0.709)]
    panel("lamp swing", "chrome", skin, rounded(curve, [0.002, 0.1, 0.05, 0.05, 0.05, 0.002, 0.002, 0.05, 0.05, 0.05, 0.1, 0.002], 0.01), facing, roll=0.002, deep=0.03, sunk=0.014, cell=0.01, mirror=True)
    turn = rounded([(-0.478, 0.716), (-0.410, 0.732), (-0.372, 0.752), (-0.335, 0.788), (-0.398, 0.777), (-0.432, 0.758)], [0.006, 0.05, 0.05, 0.004, 0.05, 0.05], 0.012)
    panel("indicator", "white lamp", skin, turn, facing, roll=0.003, deep=0.03, sunk=0.022, cell=0.012, mirror=True)


def front():
    for build in (wings, hood, bumper, slim_grille, wide_grille, lamps):
        build()
