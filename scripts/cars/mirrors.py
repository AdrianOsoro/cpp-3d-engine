"""Outside mirrors after a line traced from ahead: a cap over a black shell, with the lamp that some have between the two."""
import numpy as np

from panels import keep, keep_ring, rounded

COUNT = 72


class Mirror:
    """`outline`: (x, z) from ahead, from the cap's inner foot over the top to the outer end and back below; `radii` of its corners. `at`: the place towards
    which every outline shrinks. `depth`: backwards, and how large the mirror is there. `swept`: how far its outer end lies back for each metre."""

    def __init__(self, outline, radii, at, depth, swept=0.30):
        line = np.array(rounded(outline, radii, 0.004))
        closed = np.vstack([line, line[:1]])
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))])
        even = np.linspace(0, along[-1], COUNT, endpoint=False)
        self.line = np.column_stack([np.interp(even, along, closed[:, k]) for k in range(2)])
        self.middle, self.depth, self.swept = np.array(at), np.array(depth), swept
        self.long = self.depth[-1, 0]

    def at(self, depth, size, out=0.0):  # the outline there, `out` further out
        from_middle = self.line - self.middle[[0, 2]]
        wide = from_middle * (size + out / np.linalg.norm(from_middle, axis=1)[:, None])
        back = depth + self.swept * np.clip(wide[:, 0], 0, None) * (1 - depth / self.long)
        return np.column_stack([self.middle[0] - 0.030 * (1 - size) + wide[:, 0], self.middle[1] + back, self.middle[2] + wide[:, 1]])

    def build(self, shell, cap, above, lip=0.010):
        """`above`: which places of the outline belong to the cap, which ends so far before the glass."""
        every = np.ones(COUNT, bool)
        keep_ring("mirror", shell, [self.at(d, g) for d, g in self.depth], every)
        keep_ring("mirror cap", cap, [self.at(d, g, 0.0030) - (0, 0.003, 0) for d, g in self.depth[self.depth[:, 0] < self.long - lip]], above)
        rim = [self.at(self.long, g) + (0, back, 0) for g, back in ((0.985, 0), (0.94, -0.003), (0.90, -0.006))]
        keep_ring("mirror rim", "black plastic", rim, every, facing=1)
        keep("mirror glass", "mirror", rim[-1] + (0, 0.001, 0), [tuple(range(COUNT))], np.tile((0, 1, 0), (COUNT, 1)), True)
