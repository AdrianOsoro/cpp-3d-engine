"""The skin of any round-shouldered car: one surface that goes round all of it, from the middle of the nose along the side to the middle of the tail. All
panels are cut out of it. A car brings its own measures (see ute_8_skin.py); the mathematics is here.

u goes along the line round the car as seen from above; at the sides it is y, metres behind the front axle. v is the height, and goes on along the skin
where the wing rolls over towards the bonnet."""
import numpy as np


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


class RoundSkin:
    def __init__(self, line, leans, bends, swell, shoulder, roll, soft=0.035, even=False):
        """`line`: half of the car as seen from above, (x, y) from the middle of the nose to that of the tail, its corners evened out over about `soft`.
        `leans`: how far the skin lies within that line by height, at the side, the front and the back. `bends`: at which u the front's begins and the back's,
        each with the length over which it takes over. `swell(u, v)`: how far it stands out, over the wheels. `shoulder`: height of the wing at u where it has
        rolled over, with the radius `roll`. `even`: the roll begins in the direction that the side has there, so that no light breaks at its foot."""
        self.even = even
        self.leans, self.bends, self.swell, self.shoulder, self.roll = leans, bends, swell, shoulder, roll
        self.u, self.line, self.out = self._round(np.array(line, float), soft)
        self.ahead, self.behind = float(self.u[0]), float(self.u[-1])  # u in the middle of the nose, and of the tail

    @staticmethod
    def _round(half, soft):
        whole = np.concatenate([half[3:0:-1] * (-1, 1), half, half[-2:-5:-1] * (-1, 1)])
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(whole, axis=0), axis=1))])
        fine = np.arange(0, along[-1], 0.002)
        dense = np.stack([np.interp(fine, along, whole[:, k]) for k in (0, 1)], 1)
        bell = np.exp(-0.5 * (np.arange(-60, 61) * 0.002 / soft) ** 2)
        dense = np.stack([np.convolve(np.pad(dense[:, k], 60, mode="edge"), bell / bell.sum(), "valid") for k in (0, 1)], 1)
        first, last = int(np.argmin(np.abs(dense[:len(dense) // 3, 0]))), 2 * len(dense) // 3 + int(np.argmin(np.abs(dense[2 * len(dense) // 3:, 0])))
        dense = dense[first:last + 1]
        side = int(np.argmin(np.abs(dense[:, 1])))  # there u is y
        u = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
        way = np.gradient(dense, axis=0)
        way /= np.linalg.norm(way, axis=1)[:, None]
        return u - u[side] + dense[side, 1], dense, np.stack([way[:, 1], -way[:, 0]], 1)

    def round_at(self, u):
        return tuple(np.interp(u, self.u, column) for column in (self.line[:, 0], self.line[:, 1], self.out[:, 0], self.out[:, 1]))

    def u_at(self, x):  # on the nose: where the line is so far from the middle
        front = self.u < 0
        return np.interp(np.abs(x), self.line[front, 0], self.u[front])

    def u_behind(self, x):  # and on the tail
        back = self.u > self.bends[1][0] - self.bends[1][1]
        return np.interp(-np.abs(x), -self.line[back, 0], self.u[back])

    def within(self, u, v):
        (fore, fore_long), (aft, aft_long) = self.bends
        nose, tail = smooth((fore - u) / fore_long), smooth((u - aft) / aft_long)
        side, front, rear = self.leans
        return side(v) * (1 - nose) * (1 - tail) + front(v) * nose + rear(v) * tail - self.swell(u, v)

    def side(self, uv):
        u, v = uv[:, 0], uv[:, 1]
        x, y, nx, ny = self.round_at(u)
        by = self.within(u, v)
        return np.stack([x - nx * by, y - ny * by, v], 1)

    def _foot(self, u):  # where the roll begins, and how far the skin leans there
        begins = self.shoulder(u) - 0.7 * self.roll
        for _ in range(4):
            first = np.arctan((self.within(u, begins + 0.004) - self.within(u, begins - 0.004)) / 0.008)
            begins = self.shoulder(u) - self.roll * (1 - np.sin(first))
        return begins, first

    def over(self, u, lean, on=0.0):  # the v at which the wing leans so far, and so much further on
        begins, first = self._foot(np.asarray(u, float))
        return begins + self.roll * (np.asarray(lean) - first) + on

    def wing(self, uv):  # the same, rolled over at the top
        u, v = uv[:, 0], uv[:, 1]
        x, y, nx, ny = self.round_at(u)
        if self.even:
            begins, first = self._foot(u)
            lean = np.clip(first + (v - begins) / self.roll, first, np.pi / 2)
            on = np.maximum(v - begins - self.roll * (np.pi / 2 - first), 0)
            by = self.within(u, np.minimum(v, begins)) + self.roll * (np.cos(first) - np.cos(lean)) + on
            return np.stack([x - nx * by, y - ny * by, np.where(v > begins, begins + self.roll * (np.sin(lean) - np.sin(first)) + 0.12 * on, v)], 1)
        begins = self.shoulder(u) - self.roll
        lean = np.clip((v - begins) / self.roll, 0, np.pi / 2)
        on = np.maximum(v - begins - self.roll * np.pi / 2, 0)
        by = self.within(u, np.minimum(v, begins)) + self.roll * (1 - np.cos(lean)) + on
        return np.stack([x - nx * by, y - ny * by, np.where(lean > 0, begins + self.roll * np.sin(lean) + 0.12 * on, v)], 1)

    def _both(self, u, uv, back):
        at = self.side(np.column_stack([u, uv[:, 1]]))
        return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))]) + (0, back, 0)

    def nose(self, back=0.0):  # (x to both sides, z): what is cut out of the front as seen from ahead
        return lambda uv: self._both(self.u_at(uv[:, 0]), uv, back)

    def tail(self, back=0.0):  # and the same behind
        return lambda uv: self._both(self.u_behind(uv[:, 0]), uv, back)

    def across(self, uv):  # the skin all round the nose: u from its middle, to both sides
        return self._both(np.abs(uv[:, 0]) + self.ahead, uv, 0.0)

    def stands_out(self, place, fore=0.45):
        """A place that was measured, (x, y, z), as `facets.py` wants it: where on the skin it lies, (u, z), and how many millimetres it stands out of it."""
        x, y, z = place
        u = np.arange(self.ahead, fore, 0.0005)
        skin = self.side(np.column_stack([u, np.full(len(u), z)]))
        nearest = int(np.argmin(np.hypot(skin[:, 0] - abs(x), skin[:, 1] - y)))
        _, _, out_x, out_y = self.round_at(u[nearest])
        return round(float(u[nearest]), 4), z, round(1000 * float((abs(x) - skin[nearest, 0]) * out_x + (y - skin[nearest, 1]) * out_y), 1)

    def round_nose(self, points):  # (x, z) to what across() wants
        return [(float(self.u_at(x) - self.ahead) * (1 if x >= 0 else -1), z) for x, z in points]


class Screen:
    """A windscreen. `low`, `high`: (y, z) in the middle of its foot and its top. `wide`: half its width there. `bow`: how far its sides lie further back, and
    `rise`: how much higher, at the foot and at the top. `belly`: how far it is arched."""

    def __init__(self, low, high, wide, bow, rise, belly=0.022):
        self.low, self.high, self.wide, self.bow, self.rise, self.belly = np.array(low), np.array(high), wide, bow, rise, belly

    def rim(self, t):  # half its width, from its foot to its top
        return self.wide[0] + (self.wide[1] - self.wide[0]) * t + 0.012 * np.sin(np.pi * t)

    def __call__(self, uv):  # (x, 0 to 1 upwards)
        x, t = uv[:, 0], uv[:, 1]
        part = (x / self.rim(t)) ** 2
        y = self.low[0] + (self.high[0] - self.low[0]) * t + (self.bow[0] + (self.bow[1] - self.bow[0]) * t) * part
        z = self.low[1] + (self.high[1] - self.low[1]) * t + self.belly * np.sin(np.pi * t) + (self.rise[0] + (self.rise[1] - self.rise[0]) * t) * part
        return np.stack([x, y, z], 1)


class Roof:
    """`high(y)`: its height along the middle. From x = `rim` on it rolls over to the doors, with the radius `roll`."""

    def __init__(self, high, rim, roll, belly=0.016):
        self.high, self.rim, self.roll, self.belly = high, rim, roll, belly
        self.fold = rim + roll * 1.15  # where it ends, along the skin

    def __call__(self, uv):  # (x, y); x goes on along the skin where it rolls over
        x, y = uv[:, 0], uv[:, 1]
        turn = np.clip((np.abs(x) - self.rim) / self.roll, 0, 1.15)
        out = np.where(turn > 0, self.rim + self.roll * np.sin(turn), np.abs(x))
        return np.stack([out * np.sign(x), y, self.high(y) - self.belly * (np.minimum(np.abs(x), self.rim) / self.rim) ** 2 - self.roll * (1 - np.cos(turn))], 1)
