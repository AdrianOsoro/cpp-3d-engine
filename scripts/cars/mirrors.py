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
        self.glass()

    def glass(self):
        every = np.ones(COUNT, bool)
        rim = [self.at(self.long, g) + (0, back, 0) for g, back in ((0.985, 0), (0.94, -0.003), (0.90, -0.006))]
        keep_ring("mirror rim", "black plastic", rim, every, facing=1)
        keep("mirror glass", "mirror", rim[-1] + (0, 0.001, 0), [tuple(range(COUNT))], np.tile((0, 1, 0), (COUNT, 1)), True)


class Shell(Mirror):
    """The same, its surface spread out flat, so that parts can be cut out of it with panel(): a place (x, z) on the flat lies as far from the middle as it is
    along the surface, and the outline is where the glass begins. Seams are given as seen from ahead."""

    def __init__(self, *given, **more):
        super().__init__(*given, **more)
        self.edge = self.line[::-1]  # the outline, from its inner side over the top to the outer one
        offset = self.line - self.middle[[0, 2]]
        around = np.arctan2(offset[:, 1], offset[:, 0])
        order = np.argsort(around)
        self.around, self.far = around[order], np.linalg.norm(offset, axis=1)[order]
        self.size = np.concatenate([[0], self.depth[:, 1]])
        self.back = np.concatenate([[0], self.depth[:, 0]])
        long = np.concatenate([[0], np.cumsum(np.hypot(np.diff(self.size * self.far.mean()), np.diff(self.back)))])
        even = np.linspace(0, 1, 121)
        near = np.exp(-0.5 * ((even[:, None] - even) / 0.035) ** 2)  # so that it bends evenly from one given size to the next
        near *= np.minimum(even, 1 - even)[:, None] + 1e-9 > np.abs(even[:, None] - even)  # and keeps both ends
        near /= near.sum(1)[:, None]
        self.size, self.back = (near @ np.interp(even, long / long[-1], given) for given in (self.size, self.back))
        self.share = even

    def _reach(self, places):  # from the middle, and how far the outline is in that direction
        offset = np.asarray(places, float) - self.middle[[0, 2]]
        return offset, np.interp(np.arctan2(offset[:, 1], offset[:, 0]), self.around, self.far, period=2 * np.pi)

    def skin(self, uv):
        offset, far = self._reach(uv)
        share = np.maximum(np.linalg.norm(offset, axis=1) / far, 1e-6)
        wide = offset * (np.interp(share, self.share, self.size) / share)[:, None]
        back = np.interp(share, self.share, self.back)
        back = back + self.swept * np.clip(wide[:, 0], 0, None) * (1 - back / self.long)
        return np.column_stack([self.middle[0] + wide[:, 0], self.middle[1] + back, self.middle[2] + wide[:, 1]])

    def outwards(self, places):  # for panel(): away from a line through its middle from front to back, and ahead
        return (places - self.middle - (0, 0.6 * self.long, 0)) * (1, 0.6, 1)

    def flat(self, seen):  # where on the flat a place lies that one sees from ahead at (x, z)
        offset, far = self._reach(seen)
        size = np.maximum(np.linalg.norm(offset, axis=1) / far, 1e-6)
        top = int(np.argmax(self.size)) + 1
        return self.middle[[0, 2]] + offset * (np.interp(size, self.size[:top], self.share[:top]) / size)[:, None]

    def hits(self, height, outer):  # at which place of the outline, counted in its points, it has this height
        high, side = self.edge[:, 1] - height, (self.edge[:, 0] > self.middle[0]) == outer
        for i in range(COUNT):
            k = (i + 1) % COUNT
            if side[i] and high[i] * high[k] <= 0 and high[i] != high[k]:
                return i + high[i] / (high[i] - high[k])
        raise ValueError(f"the mirror's outline is never {height} high there")

    def walk(self, start, end):
        end = end if end > start else end + COUNT
        at = np.concatenate([[start], np.arange(np.floor(start) + 1, end), [end]])
        at = at[np.concatenate([[True], np.diff(at[:-1]) > 0.4, [True]])]  # no two places all but on each other
        at = np.delete(at, -2) if len(at) > 2 and at[-1] - at[-2] < 0.4 else at
        return np.column_stack([np.interp(at, np.arange(2 * COUNT + 1), np.resize(self.edge[:, k], 2 * COUNT + 1)) for k in range(2)])

    def part(self, above=None, below=None):
        """The outline on the flat of what lies over the seam `above` and under the seam `below`. A seam: (height at the outer end, places between, height at the inner end)."""
        ends = lambda seam: (self.hits(seam[0], True), self.hits(seam[2], False))  # noqa: E731
        dense = lambda seam: np.column_stack([np.interp(np.linspace(0, len(seam[1]) - 1, 40), np.arange(len(seam[1])), np.array(seam[1])[:, k]) for k in range(2)])  # noqa: E731
        if below is None:
            outer, inner = ends(above)
            return np.concatenate([self.walk(inner, outer), self.flat(dense(above))])
        if above is None:
            outer, inner = ends(below)
            return np.concatenate([self.walk(outer, inner), self.flat(dense(below))[::-1]])
        (high_out, high_in), (low_out, low_in) = ends(below), ends(above)
        return np.concatenate([self.walk(high_out, low_out), self.flat(dense(above)), self.walk(low_in, high_in), self.flat(dense(below))[::-1]])
