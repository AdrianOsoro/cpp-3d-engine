"""The square-nosed ute's rear bumper: painted corners round a black middle that one can step on, which also holds the number plate."""
import numpy as np

from panels import box, grown, loft, panel, ring, rounded, sweep, turned
from tub import bent

HIND = (0, 1, 0)
PLAN = [(0.330, 4.485), (0.400, 4.483), (0.640, 4.470), (0.790, 4.438), (0.862, 4.385), (0.886, 4.310), (0.884, 4.240), (0.872, 4.190)]  # seen from above, from near the middle round the corner: (x, y)


def _plan():
    line = np.array(PLAN)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    path = np.stack([np.interp(np.linspace(0, along[-1], 90), along, line[:, k]) for k in range(2)], 1)
    for _ in range(14):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    return path


PATH = _plan()
ALONG = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(PATH, axis=0), axis=1))])
OUT = np.gradient(PATH, axis=0) @ np.array([[0, -1], [1, 0]])
OUT = OUT / np.linalg.norm(OUT, axis=1)[:, None]
OUT *= np.sign(OUT[0, 1])


def corner(uv):
    """`uv`: how far along PLAN, and the height. Its face stands upright, and draws in a little above and below."""
    at = np.stack([np.interp(uv[:, 0], ALONG, PATH[:, k]) for k in range(2)], 1)
    out = np.stack([np.interp(uv[:, 0], ALONG, OUT[:, k]) for k in range(2)], 1)
    lean = 0.10 * np.maximum(0.60 - uv[:, 1], 0) + 1.2 * np.maximum(uv[:, 1] - 0.66, 0) ** 2
    return np.column_stack([at - out * lean[:, None], uv[:, 1]])


def along(x):  # how far along PLAN it is out to `x`, as seen from behind
    behind = slice(0, int(np.argmax(PATH[:, 0])))
    return float(np.interp(x, PATH[behind, 0], ALONG[behind]))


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


def tow_hitch():
    """The socket under the bumper, and in it the bent tongue with its ball; the beam that carries them hides behind the bumper."""
    box("tow bar", "black plastic", (-0.52, 4.10, 0.455), (0.52, 4.17, 0.525), 0.006)
    for low, high in (((-0.038, 4.12, 0.437), (0.038, 4.46, 0.447)), ((-0.038, 4.12, 0.503), (0.038, 4.46, 0.513)), ((-0.038, 4.12, 0.437), (-0.028, 4.46, 0.513)), ((0.028, 4.12, 0.437), (0.038, 4.46, 0.513))):
        box("tow socket", "black plastic", low, high, 0.002)
    box("tow label", "plate", (-0.030, 4.4595, 0.516), (0.030, 4.4605, 0.518), 0.0002)
    tongue = bent([(0, 4.30, 0.475), (0, 4.500, 0.475), (0, 4.530, 0.420), (0, 4.655, 0.417)], 40, 8)
    sweep("tow tongue", "dark metal", tongue, [(-0.025, -0.011), (0.025, -0.011), (0.025, 0.011), (-0.025, 0.011)], (0, 0.2, 1))
    turn = np.linspace(-1.15, np.pi / 2, 16)
    turned("tow ball", "chrome", (0, 4.613, 0.4275), (0, 0, 1), [(0, 0.020), (0.006, 0.020), (0.008, 0.013), (0.022, 0.0125), *[(0.045 + 0.025 * np.sin(t), 0.025 * np.cos(t)) for t in turn[1:]]], 32)
    turned("tow nut", "chrome", (0, 4.613, 0.407), (0, 0, -1), [(0, 0.017), (0.014, 0.017), (0.014, 0.008), (0.024, 0.008), (0.024, 0)], 6)
    sweep("tow pin", "chrome", bent([(-0.050, 4.40, 0.475), (0.050, 4.40, 0.475), (0.085, 4.42, 0.462)], 24, 4), ring(0.0065, 10), (0, 0, 1))


def painted():
    end = float(np.interp(-4.262, -PATH[:, 1], ALONG))  # where on the car's side the paint ends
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
        u = np.array([(along(x), 0.662)])
        at, n = corner(u)[0], np.array([np.interp(u[0, 0], ALONG, OUT[:, 0]), np.interp(u[0, 0], ALONG, OUT[:, 1]), 0])
        turned("bumper eye", "dark", tuple(at + n * 0.002), tuple(n), [(-0.004, 0.0145), (0.0015, 0.0145), (0.0015, 0.0)], 28, mirror=True)
        turned("bumper eye", stuff, tuple(at + n * 0.002), tuple(n), [(-0.004, 0.0125), (0.0025, 0.0125), (0.0040, 0.0105), (0.0040, 0)], 28, mirror=True)
    box("behind the bumper", "dark", (-0.80, 4.16, 0.58), (0.80, 4.335, 0.715), 0.02)
    tow_hitch()
