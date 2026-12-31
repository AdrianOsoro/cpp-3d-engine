"""The front of the sedan: wings, bonnet, bumper, the slim grille above, the wide one below between two bright brackets, lamps."""
import numpy as np

from panels import circle, grown, panel, rounded, smooth, sweep
from sedan_8_grille import BRACKET, MOUTH, POINT, wide_grille
from sedan_8_lamp import lamps
from sedan_8_skin import AHEAD, BONNET_EDGE, BONNET_FRONT, BONNET_SIDE, GAP, TYRE, ahead, bonnet, nose, skin, up_to, whole

LEFT, FORE = (1, 0, 0), (0, -1, 0)
ARCH = smooth([(-0.388, 0.215), (-0.395, 0.300), (-0.384, 0.395), (-0.345, 0.490), (-0.285, 0.580), (-0.200, 0.655), (-0.095, 0.704), (0.010, 0.716), (0.115, 0.698), (0.215, 0.648), (0.300, 0.572), (0.358, 0.480), (0.390, 0.385), (0.415, 0.300), (0.434, 0.215)], 2)  # over the front wheel, (u, v)
DOOR = [(0.500, 0.256), (0.471, 0.365), (0.445, 0.509), (0.436, 0.653), (0.438, 0.768), (0.437, 0.828), (0.448, 0.897), (0.478, 0.966)]  # the front door's fore edge
FOOT = tuple(up_to([(0.374, 0.972)])[0])  # where the post beside the windscreen stands on the wing
SEAM = [(-0.221, 0.640), (-0.317, 0.681), (-0.404, 0.720)]  # between wing and bumper
SLIM_LOW = [(-0.915, 0.728), (-1.013, 0.712), (-1.099, 0.695), (-1.193, 0.678), (-1.293, 0.659), (-1.375, 0.643), (-1.414, 0.628), (-1.450, 0.606), (-1.490, 0.592), (AHEAD, 0.589)]
SLIM_TOP = [(AHEAD, 0.706), (-1.462, 0.708), (-1.320, 0.726), (-1.116, 0.750), (-0.935, 0.770), (-0.875, 0.776)]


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
    arch = [(u, v) for u, v in ARCH[::-1] if u < -0.225]
    line = rounded(whole([*SLIM_LOW[::-1], *lamp[::-1], *SEAM[::-1], *arch, *foot, *BRACKET[::-1], *POINT, *MOUTH]), 0.004, 0.02)
    panel("bumper", "paint", nose(), grown(line, -GAP), FORE, cell=0.016, deep=0.025)
    strip = rounded(whole([*SLIM_TOP, (-0.867, 0.7785), *BONNET_FRONT]), 0.003, 0.02)
    panel("strip above the grille", "paint", nose(), grown(strip, -GAP), FORE, cell=0.014, deep=0.02)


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


def front():
    for build in (wings, hood, bumper, slim_grille, wide_grille, lamps):
        build()
