"""What any ute has behind its cab: the inside of its tub; and how to bend a tube."""
import numpy as np

from panels import box


class Rolled:
    """The metal of a tub: `skin`, a RoundSkin, up to where it begins to roll over, `bends`; then a round bend that gets as high as `edge`, and a little flat, inwards.
    `over`: how far that goes on along itself. The tailgate begins to roll `later`."""

    def __init__(self, skin, bends, edge, over, later=0.016):
        self.skin, self.bends, self.high, self.long, self.later = skin, bends, edge, over, later

    def _roll(self, at, out, lean, v):
        """Beyond the edge at `at`. `out`: outwards there; `lean`: at which angle it arrives, from upright; `v`: how far on, as a share of all of it."""
        bend = (self.high - at[:, 2]) / (1 - np.sin(lean))  # its radius
        turn = lean + np.minimum(v / 0.65, 1) * (np.pi / 2 - lean)
        inwards = bend * (np.cos(lean) - np.cos(turn)) + 0.040 * np.maximum(v - 0.65, 0) / 0.35
        return at + np.column_stack([-out * inwards[:, None], bend * (np.sin(turn) - np.sin(lean))])

    def side(self, uv):
        edge = lambda z: self.skin.side(np.column_stack([uv[:, 0], z]))  # noqa: E731
        low, beyond = edge(np.minimum(uv[:, 1], self.bends)), uv[:, 1] > self.bends
        at, before = edge(np.full(len(uv), self.bends)), edge(np.full(len(uv), self.bends - 0.012))
        lean = np.arctan(np.linalg.norm((at - before)[:, :2], axis=1) / 0.012)
        out = np.column_stack(self.skin.round_at(uv[:, 0])[2:])
        low[beyond] = self._roll(at, out, lean, (uv[:, 1] - self.bends) / self.long)[beyond]
        return low

    def gate(self, uv):
        tail, bends = self.skin.tail(), self.bends + self.later
        low, beyond = tail(np.column_stack([uv[:, 0], np.minimum(uv[:, 1], bends)])), uv[:, 1] > bends
        if beyond.any():
            at = tail(np.column_stack([uv[:, 0], np.full(len(uv), bends)]))
            low[beyond] = self._roll(at, np.tile((0.0, 1.0), (len(uv), 1)), np.full(len(uv), 0.12), (uv[:, 1] - bends) / self.long)[beyond]
        return low


def inner_tub(front, back, floor, high, axle, wide=0.80):
    """Lined in black, with boxes over the wheels. `front` and `back`: its ends; `floor` and `high`: from where to where it reaches; `wide`: half its front wall."""
    box("tub floor", "black plastic", (-0.76, front + 0.02, floor - 0.03), (0.76, back, floor), 0.005)
    for y in np.linspace(front + 0.12, back - 0.07, 14):
        box("tub floor rib", "black plastic", (-0.52, y - 0.028, floor - 0.01), (0.52, y + 0.028, floor + 0.010), 0.006)
    box("tub wall", "black plastic", (0.735, front + 0.02, floor - 0.02), (0.775, back, high - 0.004), 0.01, True)
    box("wheel box", "black plastic", (0.56, axle - 0.44, floor - 0.02), (0.76, axle + 0.44, floor + 0.16), 0.05, True)
    box("tub front", "paint", (-wide, front, 0.80), (wide, front + 0.030, high + 0.006), 0.008)
    box("tub front cover", "black plastic", (0.02 - wide, front + 0.028, floor), (wide - 0.02, front + 0.045, high - 0.02), 0.008)
    box("under the tub", "dark", (-0.72, front + 0.05, 0.72), (0.72, back - 0.07, 0.82), 0.02)


def bent(line, many=70, rounds=10):
    """A tube's middle line from its corners: evenly spaced points, its bends rounded the more the more `rounds` it gets."""
    line = np.asarray(line, float)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    path = np.stack([np.interp(np.linspace(0, along[-1], many), along, line[:, k]) for k in range(line.shape[1])], 1)
    for _ in range(rounds):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    return path
