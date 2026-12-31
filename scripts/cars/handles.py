"""Door handles of today's cars: a grip over a round hollow that is pressed into the door, so that a hand fits behind it."""
import numpy as np

from panels import keep
from round_skin import smooth

SQUARE = 0.62  # how square a hollow is: 1 is an ellipse


class Hollows:
    """One behind each handle. `middles`: (y, z) of each; `size`: half as wide and as high; `deep`: in metres."""

    def __init__(self, skin, middles, size, deep=0.020):
        self.skin, self.middles, self.size, self.deep = skin, np.array(middles, float), np.array(size), deep

    def __call__(self, uv):  # the skin with the hollows in it
        deep = np.zeros(len(uv))
        for middle in self.middles:
            far = (np.abs((uv - middle) / self.size) ** (2 / SQUARE)).sum(1) ** (SQUARE / 2)
            deep += self.deep * smooth((1 - far) / 0.42)
        return self.skin(uv) - np.column_stack([deep, np.zeros((len(uv), 2))])

    def folds(self, points=40):  # where the metal bends sharply
        t = np.linspace(0, 2 * np.pi, points + 1)
        square = np.column_stack([np.sign(c) * np.abs(c) ** SQUARE for c in (np.cos(t), np.sin(t))])
        rings = [middle + share * self.size * square for middle in self.middles for share in (1.0, 0.80, 0.60)]
        return [(a, b) for line in rings for a, b in zip(line[:-1], line[1:])]


def grip(skin, y, z, shape, stuff, around=20):
    """`shape`: from its fore end to the hind one (y, upper edge, lower edge, how far out its middle lies, half as thick), the first three from (y, z)."""
    along, up, low, out, thick = np.array(shape).T
    even = np.linspace(-1, 1, 41)
    even = (even + 0.5 * np.sin(np.pi * even) / np.pi) * abs(along).max()  # closer together at the ends
    up, low, out, thick = (np.interp(even, along, c) for c in (up, low, out, thick))
    turn = np.linspace(0, 2 * np.pi, around, endpoint=False)
    round_ = np.column_stack([np.sign(c) * np.abs(c) ** 0.75 for c in (np.cos(turn), np.sin(turn))])
    foot = skin(np.array([(y, z)]))[0, 0]
    places = np.stack([foot + out[:, None] + thick[:, None] * round_[None, :, 0], np.repeat((y + even)[:, None], around, 1), z + (up + low)[:, None] / 2 + (up - low)[:, None] / 2 * round_[None, :, 1]], 2)
    places = places.reshape(-1, 3)
    faces = [(i * around + k, (i + 1) * around + k, (i + 1) * around + (k + 1) % around, i * around + (k + 1) % around) for i in range(len(even) - 1) for k in range(around)]
    keep("handle", stuff, places, faces, None, True)
