"""The square-nosed ute's rear bumper: painted corners round a black middle that one can step on, which also holds the number plate."""
import numpy as np

from bumpers import Bend, tow_hitch
from panels import box, grown, loft, panel, rounded, sweep

HIND = (0, 1, 0)
BEND = Bend([(0.330, 4.485), (0.400, 4.483), (0.640, 4.470), (0.790, 4.438), (0.862, 4.385), (0.886, 4.310), (0.884, 4.240), (0.872, 4.190)],
            lambda z: 0.10 * np.maximum(0.60 - z, 0) + 1.2 * np.maximum(z - 0.66, 0) ** 2)
PATH, ALONG, OUT, along, corner = BEND.path, BEND.along, BEND.out, BEND.at, BEND.face


DEPTH, NARROWS = 0.135, 0.030  # of the hollow in the middle; so much narrower on either side is its back
OPENING = [(0.349, 0.728), (0.344, 0.722), (0.292, 0.622), (0.274, 0.602), (0.252, 0.597)]  # its edge, from its upper corner to its floor


def face(uv):
    return np.stack([uv[:, 0], np.interp(np.abs(uv[:, 0]), PATH[:20, 0], PATH[:20, 1]), uv[:, 1]], 1)


def wall(uv):
    """`uv`: how far in, and the height."""
    x = np.interp(uv[:, 1], *np.array(OPENING[::-1])[:, ::-1].T)
    return np.stack([x - NARROWS * uv[:, 0] / DEPTH, 4.481 - uv[:, 0], uv[:, 1]], 1)


def middle():
    """One steps into its hollow, at whose back hangs the number plate."""
    half = [(0, 0.540), (0.200, 0.540), (0.368, 0.497), (0.411, 0.631), (0.434, 0.694), (0.446, 0.722), OPENING[1], *OPENING[2:], (0, 0.597)]
    line = np.array([*half[1:-1], *[(-x, z) for x, z in half[-2:0:-1]]])
    radii = [0.03, 0.006, 0.2, 0.01, 0.008, 0.006, 0.05, 0.02, 0.02]
    panel("bumper middle", "black plastic", face, rounded(line, [*radii, *radii[::-1]], 0.012), HIND, roll=0.004, deep=0.02, cell=0.016)
    slot = rounded([(0.022, 0.640), (0.080, 0.640), (0.066, 0.712), (0.022, 0.712)], 0.010, 0.012)  # to hold on to
    edge = rounded([(0.0, 0.610), (DEPTH, 0.610), (DEPTH, 0.726), (0.0, 0.7215)], 0.003)
    panel("bumper wall", "black plastic", wall, edge, (-1, 0.3, 0), [slot], roll=0.002, deep=0.006, cell=0.016, mirror=True)
    panel("bumper slot", "dark", wall, grown(slot, 0.004), (-1, 0.3, 0), sunk=0.022, cell=0.02, mirror=True)
    # The floor and the bend up into the walls, with ribs to stand on.
    bend = np.array([(0.292, 0.622), (0.284, 0.610), (0.274, 0.602), (0.262, 0.598), (0.250, 0.597)])
    rim = np.concatenate([bend, np.column_stack([np.linspace(0.23, -0.23, 24), np.full(24, 0.597)]), bend[::-1] * (-1, 1)])
    ahead = np.column_stack([rim[:, 0] * (1 - NARROWS / 0.292), np.full(len(rim), 4.481 - DEPTH), rim[:, 1]])
    loft("bumper floor", "black plastic", np.column_stack([rim[:, 0], np.full(len(rim), 4.481), rim[:, 1]]), ahead, 0.0, (0, 0, 1), mirror=False)
    for y in np.linspace(4.375, 4.470, 6):
        box("bumper step", "black rubber", (-0.225, y - 0.005, 0.590), (0.225, y + 0.005, 0.6005), 0.002)
    back = lambda uv: np.stack([uv[:, 0], 4.481 - DEPTH + 0.002 - 0.12 * np.maximum(uv[:, 1] - 0.728, 0), uv[:, 1]], 1)  # noqa: E731
    panel("bumper back", "black plastic", back, rounded([(-0.38, 0.59), (0.38, 0.59), (0.38, 0.778), (-0.38, 0.778)], 0.01), HIND, roll=0.004, deep=0.03, cell=0.03, creases=(0.728,))


def painted():
    end = BEND.beside(4.262)  # where on the car's side the paint ends
    return rounded([(along(0.372), 0.515), (along(0.465), 0.516), (along(0.495), 0.529), (along(0.563), 0.561), (along(0.641), 0.571), (end - 0.02, 0.580), (end, 0.620), (end - 0.012, 0.701), (along(0.453), 0.698), (along(0.438), 0.692), (along(0.415), 0.631)],
                   [0.008, 0.04, 0.05, 0.06, 0.06, 0.02, 0.04, 0.014, 0.012, 0.012, 0.2], 0.014)


def bumper():
    paint = painted()
    black = rounded([(along(0.374), 0.500), (along(0.500), 0.507), (along(0.565), 0.538), (along(0.645), 0.553), (ALONG[-1] - 0.02, 0.565), (ALONG[-1] - 0.002, 0.60), (ALONG[-1] - 0.002, 0.722), (along(0.374), 0.722)], [0.004, 0.05, 0.05, 0.05, 0.02, 0.02, 0.012, 0.004], 0.02)
    panel("bumper corner", "black plastic", corner, black, (0.3, 0.9, 0), roll=0.004, deep=0.05, sunk=0.003, cell=0.02, mirror=True)
    panel("painted bumper", "paint", corner, paint, (0.3, 0.9, 0), roll=0.004, deep=0.012, sunk=-0.003, cell=0.014, mirror=True)
    # What one steps on, with ribs across.
    steps = [(-0.160, -0.02), (-0.002, -0.004), (-0.006, 0.006), (-0.014, 0.010), (-0.160, 0.010)]
    top = np.column_stack([PATH[6:] - OUT[6:] * 0.004, np.full(len(PATH) - 6, 0.720)])
    outwards = np.column_stack([OUT[6:], np.zeros(len(OUT) - 6)])
    side = np.sign(np.cross(np.gradient(top, axis=0), (0, 0, 1))[0] @ outwards[0])  # which way `aside` counts there
    sweep("bumper top", "black plastic", top, [(side * a, b) for a, b in steps], mirror=True)
    for u in np.arange(along(0.47), along(0.84), 0.052):
        a, b = corner(np.array([(u, 0.72), (u + 0.022, 0.72)]))
        n = np.array([np.interp(u, ALONG, OUT[:, 0]), np.interp(u, ALONG, OUT[:, 1]), 0])
        sweep("bumper rib", "black rubber", [(a + b) / 2 - n * 0.012 + (0, 0, 0.011), (a + b) / 2 - n * 0.105 + (0, 0, 0.011)], [(-0.013, -0.004), (0.013, -0.004), (0.011, 0.003), (-0.011, 0.003)], mirror=True)
    middle()
    box("rear plate", "gloss black", (-0.186, 4.351, 0.629), (0.186, 4.357, 0.730), 0.002)
    for x, stuff in ((0.722, "paint"), (0.388, "black plastic")):
        BEND.eye(x, 0.662, stuff)
    box("behind the bumper", "dark", (-0.80, 4.16, 0.58), (0.80, 4.335, 0.715), 0.02)
    tow_hitch(4.613, 0.475)
    box("tow label", "plate", (-0.030, 4.4595, 0.516), (0.030, 4.4605, 0.518), 0.0002)
