"""The front of the sedan: wings, bonnet, the painted beak with a slim opening in it, the crossed pillars under that, the corners of the bumper, lamps."""
import numpy as np

from badge import badge
from bumpers import parking_eye
from panels import box, grown, panel, rounded, smooth, sweep
from sedan_8_grille import BAR_LOW, BAR_TOP, BEAK, PILLAR_IN, PILLAR_OUT, VENT_TOP, wide_grille
from sedan_8_lamp import lamps
from sedan_8_skin import AHEAD, BONNET_EDGE, BONNET_FRONT, BONNET_SIDE, GAP, TYRE, ahead, bonnet, crease_at, nose, skin, up_to, whole

LEFT, FORE = (1, 0, 0), (0, -1, 0)
ARCH = smooth([(-0.388, 0.215), (-0.395, 0.300), (-0.384, 0.395), (-0.345, 0.490), (-0.285, 0.580), (-0.200, 0.655), (-0.095, 0.704), (0.010, 0.716), (0.115, 0.698), (0.215, 0.648), (0.300, 0.572), (0.358, 0.480), (0.390, 0.385), (0.415, 0.300), (0.434, 0.215)], 2)  # over the front wheel, (u, v)
DOOR = [(0.500, 0.256), (0.471, 0.365), (0.445, 0.509), (0.436, 0.653), (0.438, 0.768), (0.437, 0.828), (0.448, 0.897), (0.478, 0.966)]  # the front door's fore edge
FOOT = tuple(up_to([(0.374, 0.972)])[0])  # where the post beside the windscreen stands on the wing
SEAM = [(-0.221, 0.640), (-0.317, 0.681), (-0.404, 0.720)]  # between wing and bumper
SLIM_LOW = [(-0.968, 0.7655), (-1.035, 0.742), (-1.179, 0.702), (-1.314, 0.667), (-1.397, 0.640), (-1.443, 0.599), (-1.478, 0.583), (AHEAD, 0.576)]
SLIM_TOP = [(AHEAD, 0.726), (-1.441, 0.729), (-1.273, 0.732), (-1.135, 0.748), (-0.968, 0.7705)]
LAMP_LOW = [(-0.486, 0.7015), (-0.612, 0.6825), (-0.763, 0.6635), (-0.917, 0.6425), (-1.015, 0.6250), (-1.039, 0.6265)]  # the lamp's edges, along its foot
LAMP_IN = [(-1.039, 0.6265), (-1.019, 0.6545), (-0.975, 0.6895), (-0.929, 0.7245), (-0.867, 0.7785)]  # and up towards the bonnet


def beaked(back=0.0):
    """The front, but that the beak stands out of it, the more so towards the middle."""
    flat = nose(back)

    def skin_(uv):
        out = 0.030 * np.exp(-((uv[:, 1] - 0.590) / 0.075) ** 2) * np.clip((0.50 - np.abs(uv[:, 0])) / 0.40, 0, 1) ** 0.7
        return flat(uv) - np.outer(out, (0, 1, 0))
    return skin_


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
    ways = np.linspace(-0.86, 0.11, 25)
    panel("bonnet", "paint", bonnet, grown(rounded(line, 0.008, 0.02), -GAP), (0, -0.2, 1), deep=0.03, cell=0.015, folds=[((s * crease_at(a), a), (s * crease_at(b), b)) for s in (1, -1) for a, b in zip(ways, ways[1:])])


def bumper():
    """The painted corners: from the lamp down beside the vent, and back to the wheel."""
    arch = [(u, v) for u, v in ARCH[::-1] if u < -0.225]
    line = rounded(ahead([*LAMP_LOW[:-1], *PILLAR_OUT[1:3], *VENT_TOP, (-0.442, 0.180), (-0.386, 0.186), *arch[::-1], *SEAM]), 0.003, 0.02)
    panel("bumper", "paint", nose(), grown(line, -GAP), (0.5, -0.8, 0), cell=0.016, deep=0.03, mirror=True)
    for s in (1, -1):
        parking_eye(nose(), (s * (-0.640 - AHEAD), 0.590), FORE)


def beak():
    slim = rounded(whole([*SLIM_TOP, *SLIM_LOW]), 0.004, 0.02)
    outer = rounded(whole([(AHEAD, 0.794), *BONNET_FRONT[-2::-1], *LAMP_IN[::-1], *BEAK]), 0.004, 0.02)
    panel("beak", "paint", beaked(), grown(outer, -GAP), FORE, [slim], roll=0.0035, cell=0.013, deep=0.05)
    panel("slim grille", "gloss black", beaked(), grown(slim, 0.003), FORE, sunk=0.030, deep=0.02, cell=0.02)
    for part, half in ((0.42, 0.0024), (0.74, 0.0020)):
        a = np.linspace(0.085, 0.540, 40)
        lower, upper = np.interp(a, *np.array(ahead(SLIM_LOW)[::-1]).T), np.interp(a, *np.array(ahead(SLIM_TOP)).T)
        for s in (1, -1):
            path = beaked(0.020)(np.column_stack([s * a, lower + (upper - lower) * part]))
            sweep("slim bar", "satin black", path, [(-0.010, -half), (0.010, -half), (0.010, half), (-0.010, half)], (0, 0, 1))
    badge(beaked(-0.004), (0, 0.650), (0.072, 0.050), (0.066, 0.046), (0.005, 0.006))
    eye = float(beaked()(np.array([(0.0, 0.550)]))[0, 1])
    box("front eye", "gloss black", (-0.015, eye - 0.004, 0.530), (0.015, eye + 0.020, 0.556), 0.004)


def pillars():
    """From each lamp one runs inwards to the bar over the mouth, and from there outwards again to the ground."""
    upper = [(AHEAD, BAR_TOP), (-1.194, BAR_TOP), (-1.168, 0.563), (-1.083, 0.628), (-1.062, 0.645)]
    line = rounded(whole([*upper, *PILLAR_OUT, (-1.000, 0.285), *PILLAR_IN[::-1], (AHEAD, BAR_LOW)]), 0.003, 0.02)
    panel("pillars", "gloss black", nose(0.010), grown(line, -0.001), FORE, roll=0.004, deep=0.035, cell=0.012)


def front():
    for build in (wings, hood, bumper, beak, pillars, wide_grille, lamps):
        build()
