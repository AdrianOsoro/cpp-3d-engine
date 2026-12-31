"""What bumpers share: the line they follow round the car's corner, the hitch below them, and the round eyes that measure the distance when parking."""
import numpy as np

from panels import box, looks, ring, sweep, turned
from tub import bent


class Bend:
    """Seen from above, from near the middle round the corner: points (x, y), evenly spaced and rounded. `lean(z)`: how far the face draws in at a height."""

    def __init__(self, plan, lean, many=90, rounds=14):
        line = np.array(plan)
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
        path = np.stack([np.interp(np.linspace(0, along[-1], many), along, line[:, k]) for k in range(2)], 1)
        for _ in range(rounds):
            path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
        self.path, self.lean = path, lean
        self.along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
        out = np.gradient(path, axis=0) @ np.array([[0, -1], [1, 0]])
        out = out / np.linalg.norm(out, axis=1)[:, None]
        self.out = out * np.sign(out[0, 1])
        self.end = float(self.along[-1])

    def outwards(self, u):
        return np.stack([np.interp(u, self.along, self.out[:, k]) for k in range(2)], -1)

    def face(self, uv):
        """`uv`: how far along the line, and the height."""
        at = np.stack([np.interp(uv[:, 0], self.along, self.path[:, k]) for k in range(2)], 1)
        return np.column_stack([at - self.outwards(uv[:, 0]) * self.lean(uv[:, 1])[:, None], uv[:, 1]])

    def at(self, x):  # how far along it is out to `x`, as seen from behind
        behind = slice(0, int(np.argmax(self.path[:, 0])))
        return float(np.interp(x, self.path[behind, 0], self.along[behind]))

    def beside(self, y):  # and how far to `y` on the car's side
        return float(np.interp(-y, -self.path[:, 1], self.along))

    def eye(self, x, z, stuff):
        """One of the eyes with which the car feels its way backwards."""
        u = np.array([(self.at(x), z)])
        at, n = self.face(u)[0], np.array([*self.outwards(u[0, 0]), 0])
        turned("bumper eye", "dark", tuple(at + n * 0.002), tuple(n), [(-0.004, 0.0145), (0.0015, 0.0145), (0.0015, 0.0)], 28, mirror=True)
        turned("bumper eye", stuff, tuple(at + n * 0.002), tuple(n), [(-0.004, 0.0125), (0.0025, 0.0125), (0.0040, 0.0105), (0.0040, 0)], 28, mirror=True)


def tow_hitch(ball, z, wide=0.52, tall=0.070):
    """A beam behind the bumper, half as wide as `wide` says; under it the socket, and in that the bent tongue with its ball, `ball` behind the front axle.
    `z`: the tongue's height within the socket; `tall`: the beam's height."""
    y = ball - 4.613  # the rest is counted from the ball
    box("tow bar", "black plastic", (-wide, y + 4.10, z - 0.020), (wide, y + 4.17, z - 0.020 + tall), 0.006)
    for low, high in (((-0.038, 4.12, -0.038), (0.038, 4.46, -0.028)), ((-0.038, 4.12, 0.028), (0.038, 4.46, 0.038)), ((-0.038, 4.12, -0.038), (-0.028, 4.46, 0.038)), ((0.028, 4.12, -0.038), (0.038, 4.46, 0.038))):
        box("tow socket", "black plastic", (low[0], y + low[1], z + low[2]), (high[0], y + high[1], z + high[2]), 0.002)
    tongue = bent([(0, y + 4.30, z), (0, y + 4.500, z), (0, y + 4.530, z - 0.055), (0, y + 4.655, z - 0.058)], 40, 8)
    sweep("tow tongue", "dark metal", tongue, [(-0.025, -0.011), (0.025, -0.011), (0.025, 0.011), (-0.025, 0.011)], (0, 0.2, 1))
    turn = np.linspace(-1.15, np.pi / 2, 16)
    turned("tow ball", "chrome", (0, ball, z - 0.0475), (0, 0, 1), [(0, 0.020), (0.006, 0.020), (0.008, 0.013), (0.022, 0.0125), *[(0.045 + 0.025 * np.sin(t), 0.025 * np.cos(t)) for t in turn[1:]]], 32)
    turned("tow nut", "chrome", (0, ball, z - 0.068), (0, 0, -1), [(0, 0.017), (0.014, 0.017), (0.014, 0.008), (0.024, 0.008), (0.024, 0)], 6)
    sweep("tow pin", "chrome", bent([(-0.050, y + 4.40, z), (0.050, y + 4.40, z), (0.085, y + 4.42, z - 0.013)], 24, 4), ring(0.0065, 10), (0, 0, 1))


def parking_eye(skin, place, facing):
    """A round piece of the bumper's own colour, flush with `skin` at `place`, in a thin dark ring."""
    place = np.array([place], float)
    at, way = skin(place)[0], looks(skin, place, facing)[0][0]
    turned("parking eye's ring", "dark", at, way, [(-0.004, 0.0122), (0.0004, 0.0120), (0.0004, 0.0100)], 36)
    turned("parking eye", "paint", at, way, [(-0.004, 0.0109), (0.0007, 0.0107), (0.0010, 0.0098), (0.0010, 0.0)], 36)
