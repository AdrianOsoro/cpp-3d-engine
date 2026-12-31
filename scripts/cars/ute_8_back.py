"""Below the rounder ute's tailgate: a black bumper with shining corners and a hollow for the number plate, the tow hitch, mud flaps and the exhaust's end."""
import numpy as np

from bumpers import Bend, tow_hitch
from panels import box, grown, loft, panel, rounded, turned

HIND = (0, 1, 0)
BEND = Bend([(0.280, 4.322), (0.430, 4.318), (0.600, 4.303), (0.750, 4.268), (0.840, 4.212), (0.879, 4.130), (0.885, 4.050), (0.881, 3.985)], lambda z: 0.10 * np.maximum(0.62 - z, 0) + 0.32 * np.maximum(z - 0.745, 0))
WALL = [(0.2875, 0.762), (0.2800, 0.715), (0.2660, 0.622), (0.2580, 0.606), (0.2440, 0.600)]  # the edge of the hollow, from its top to its floor
DEEP = 4.150  # its back


def corners():
    at, beside = BEND.at, BEND.beside
    facing = (0.3, 0.9, 0)
    body = [(at(0.334), 0.5575), (at(0.470), 0.557), (at(0.780), 0.586), (beside(4.180), 0.581), (beside(4.000), 0.584), (beside(4.052), 0.741), (beside(4.068), 0.791), (beside(4.093), 0.857), (at(0.858), 0.866), (at(0.768), 0.863), (at(0.679), 0.777), (at(0.550), 0.779), (at(0.406), 0.777), (at(0.383), 0.755), (at(0.366), 0.700)]
    panel("bumper corner", "black plastic", BEND.face, rounded(body, [0.004, 0.1, 0.1, 0.03, 0.02, 0.1, 0.1, 0.012, 0.1, 0.030, 0.040, 0.2, 0.020, 0.020, 0.2], 0.016), facing, roll=0.007, deep=0.05, cell=0.016, creases=(0.748,), mirror=True)
    gloss = [(at(0.362), 0.569), (at(0.477), 0.569), (at(0.782), 0.600), (beside(4.180), 0.597), (beside(4.012), 0.599), (beside(4.056), 0.738), (at(0.843), 0.744), (at(0.559), 0.748), (at(0.412), 0.742), (at(0.393), 0.720), (at(0.375), 0.640)]
    panel("bright corner", "gloss black", BEND.face, rounded(gloss, [0.006, 0.1, 0.1, 0.03, 0.012, 0.012, 0.1, 0.2, 0.020, 0.020, 0.2], 0.016), facing, roll=0.004, deep=0.012, sunk=-0.0035, cell=0.014, mirror=True)
    for x, z in ((0.798, 0.707), (0.442, 0.711)):
        BEND.eye(x, z, "gloss black")
    # What one steps on, from the edge towards the tailgate.
    xs = np.linspace(0.40, 0.676, 14)
    edge = BEND.face(np.array([(at(x), 0.778) for x in xs])) - (0, 0.004, 0)
    loft("bumper top", "black plastic", edge, np.column_stack([edge[:, 0], np.full(14, 4.12), np.full(14, 0.781)]), 0.0, (0, 0, 1))
    xs = np.linspace(0.768, 0.858, 8)
    edge = BEND.face(np.array([(at(x), 0.8635) for x in xs])) - (0, 0.004, 0)
    loft("bumper shoulder", "black plastic", edge, np.column_stack([edge[:, 0] - 0.03, np.full(8, 4.10), np.full(8, 0.866)]), 0.0, (0, 0, 1))


def middle():
    """A frame that stands a little proud, and in its hollow the number plate."""
    rim = np.array([*WALL, *[(-x, z) for x, z in WALL[::-1]]])
    half = [(0.383, 0.765), (0.372, 0.737), (0.341, 0.600), (0.318, 0.558)]
    line = np.array([*half, *[(-x, z) for x, z in half[::-1]], *rim[::-1]])
    radii = [0.010, 0.03, 0.05, 0.02, 0.02, 0.05, 0.03, 0.010, 0.006, 0.1, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.1, 0.006]
    face = lambda uv: np.stack([uv[:, 0], 4.330 - 0.08 * uv[:, 0] ** 2, uv[:, 1]], 1)  # noqa: E731
    panel("bumper middle", "black plastic", face, rounded(line, radii, 0.012), HIND, roll=0.0055, deep=0.02, cell=0.014)
    outer = np.column_stack([rim[:, 0], face(rim)[:, 1] - 0.005, rim[:, 1]])
    inner = np.column_stack([rim[:, 0] * 0.93, np.full(len(rim), DEEP), rim[:, 1] + 0.004])
    fine = lambda a: np.stack([np.interp(np.linspace(0, len(a) - 1, 40), range(len(a)), a[:, k]) for k in range(3)], 1)  # noqa: E731
    loft("bumper wall", "black plastic", fine(outer[:3]), fine(inner[:3]), 0.0, (-1, 0.1, 0))
    loft("bumper floor", "black plastic", fine(outer[2:-2]), fine(inner[2:-2]), 0.0, (0, 0.1, 1), mirror=False)
    back = lambda uv: np.stack([uv[:, 0], np.full(len(uv), DEEP), uv[:, 1]], 1)  # noqa: E731
    panel("bumper back", "black plastic", back, rounded([(-0.40, 0.590), (0.40, 0.590), (0.40, 0.812), (-0.40, 0.812)], 0.01), HIND, roll=0.004, deep=0.02, cell=0.04)
    box("rear plate", "gloss black", (-0.186, DEEP + 0.004, 0.646), (0.186, DEEP + 0.010, 0.748), 0.002)
    for x in (0.215, -0.215):
        box("plate lamp", "white lamp", (x - 0.022, DEEP + 0.002, 0.764), (x + 0.022, DEEP + 0.030, 0.778), 0.004)


def below():
    tow_hitch(4.431, 0.523, 0.56)
    for x in (0.47, 0.53):
        for z in (0.535, 0.560):
            turned("beam bolt", "chrome", (x, 3.990, z), HIND, [(-0.004, 0.011), (0.007, 0.0105), (0.008, 0.0)], 6, mirror=True)
    for back, way in ((3.545, 1), (3.553, -1)):
        flap = rounded([(0.623, 0.197), (0.946, 0.197), (0.935, 0.530), (0.640, 0.590)], 0.02)
        panel("rear flap", "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + 0.06 * (0.5 - uv[:, 1]), uv[:, 1]], 1), flap, (0, -way, 0), deep=0.006, mirror=True)
    pipe = [(-0.10, 0.030), (0.0, 0.030), (0.0, 0.0275), (-0.10, 0.0275)]
    turned("tail pipe", "exhaust steel", (-0.451, 4.02, 0.435), (0, 0.97, -0.24), pipe, 32)


def bumper():
    corners()
    middle()
    below()
    box("behind the bumper", "dark", (-0.84, 4.00, 0.60), (0.84, 4.145, 0.78), 0.02)
