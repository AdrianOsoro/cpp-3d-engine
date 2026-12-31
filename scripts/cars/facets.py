"""Creased faces on a smooth skin, as modern bumpers have them: corners that were measured, edges between them, and faces that are smooth up to the edges."""
import numpy as np
from mathutils import Vector
from mathutils.geometry import delaunay_2d_cdt

CELL, DOT = 0.016, 0.002  # of the net the faces are worked out on, and of the picture they are kept in


def _net(at, creases):
    """Triangles between the corners, small ones, none across a crease. Gives places, triangles, and the creases cut up."""
    places, pairs = [tuple(p) for p in at], []
    for a, b in creases:
        steps = max(int(np.ceil(np.linalg.norm(at[b] - at[a]) / CELL)), 1)
        line = [a, *range(len(places), len(places) + steps - 1), b]
        places += [tuple(at[a] + (at[b] - at[a]) * k / steps) for k in range(1, steps)]
        pairs += list(zip(line, line[1:]))
    low, high, fixed = at.min(0), at.max(0), np.array(places)
    rows = np.arange(low[1], high[1], CELL * 0.87)
    grid = np.concatenate([np.column_stack([np.arange(low[0] + CELL / 2 * (i % 2), high[0], CELL), np.full(len(np.arange(low[0] + CELL / 2 * (i % 2), high[0], CELL)), z)]) for i, z in enumerate(rows)])
    grid = grid[np.linalg.norm(grid[:, None] - fixed, axis=2).min(1) > CELL * 0.55]
    made, _, faces, *_ = delaunay_2d_cdt([Vector(p) for p in np.concatenate([fixed, grid])], pairs, [], 0, 1e-7)
    if len(made) != len(fixed) + len(grid):
        raise ValueError("two creases cross, or two corners are one")
    return np.array([tuple(p) for p in made]), np.array([tuple(f) for f in faces]), {frozenset(p) for p in pairs}


def _least_bent(places, faces, creases, out, gives):
    """How far each place stands out if the first ones stand out by `out` and the sheet through them bends as little as it can. At a crease it bends freely.
    `gives`: about how far in metres the first ones may move for a calmer sheet, 0 for not at all; those that lie on the skin itself stay there."""
    beside = {}
    for face in faces:
        for k in range(3):
            beside.setdefault(frozenset((face[k], face[(k + 1) % 3])), []).append(face[(k + 2) % 3])
    stiff = np.zeros((len(places), len(places)))
    for edge, tips in beside.items():
        if len(tips) != 2 or edge in creases:
            continue
        a, b = edge
        way, whole = places[b] - places[a], 0.0
        long = np.linalg.norm(way)
        share = np.zeros(4)  # of a, b and both tips in how much steeper it gets across the edge
        for k, tip in enumerate(tips):
            along = (places[tip] - places[a]) @ way / long**2
            far = abs(way[0] * (places[tip] - places[a])[1] - way[1] * (places[tip] - places[a])[0]) / long
            share += np.array([-(1 - along), -along, k == 0, k == 1]) / max(far, 1e-5)
            whole += far * long / 2
        who = [a, b, *tips]
        stiff[np.ix_(who, who)] += np.outer(share, share) * long**2 / max(whole, 1e-9)
    held = np.zeros(len(places), bool)
    held[:len(out)] = (out == 0) if gives else True
    aims = np.zeros(len(places))
    aims[:len(out)] = out
    pull = np.where(held | (np.arange(len(places)) >= len(out)), 0.0, 0.1 / gives**2 if gives else 0.0)  # 0.1: what one dent of `gives` costs in bending
    free = stiff[~held][:, ~held] + np.diag(pull[~held]) + np.eye((~held).sum()) * 1e-9 * np.trace(stiff) / len(places)
    aims[~held] = np.linalg.solve(free, (pull * aims)[~held] - stiff[~held][:, held] @ aims[held])
    return aims


class Facets:
    """`corners`: name to (u, v, millimetres out of the skin). `creases`: lines of names along which an edge runs; everywhere else it is smooth.
    `soft`: over about which way the edges are rounded. Beyond the outermost corners it is 0.
    `gives`: how exactly the corners were measured, in metres. Shiny paint shows an error of millimetres as a dent, so they may move by about that."""

    def __init__(self, corners, creases, soft=0.006, gives=0.0):
        names = list(corners)
        at, out = np.array([corners[n][:2] for n in names], float), np.array([corners[n][2] for n in names], float) / 1000
        lines = [(names.index(a), names.index(b)) for line in creases for a, b in zip(line, line[1:])]
        self.lines = [(tuple(at[a]), tuple(at[b])) for a, b in lines]
        places, faces, cut = _net(at, lines)
        self.low = at.min(0) - 6 * DOT
        self.picture = self._drawn(places, faces, _least_bent(places, faces, cut, out, gives), np.ceil(np.ptp(at, 0) / DOT).astype(int) + 13)
        self._soften(soft)

    def _soften(self, soft):
        turns = np.arange(-int(2 * soft / DOT), int(2 * soft / DOT) + 1) * DOT
        bell = np.exp(-0.5 * (turns / (soft * 0.6)) ** 2)
        for axis in (0, 1):
            self.picture = np.apply_along_axis(lambda line: np.convolve(np.pad(line, len(bell) // 2, mode="edge"), bell / bell.sum(), "valid"), axis, self.picture)

    def _drawn(self, places, faces, out, size):
        picture = np.zeros(size)
        for face in faces:
            corner, high = (places[face] - self.low) / DOT, out[face]
            first, last = np.maximum(np.ceil(corner.min(0)).astype(int), 0), np.minimum(np.floor(corner.max(0)).astype(int), size - 1)
            if (last < first).any():
                continue
            i, j = np.meshgrid(np.arange(first[0], last[0] + 1), np.arange(first[1], last[1] + 1), indexing="ij")
            (ax, ay), (bx, by), (cx, cy) = corner
            whole = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
            second = ((i - ax) * (cy - ay) - (j - ay) * (cx - ax)) / whole
            third = ((bx - ax) * (j - ay) - (by - ay) * (i - ax)) / whole
            within = np.minimum(np.minimum(second, third), 1 - second - third) > -1e-6
            picture[i[within], j[within]] = (high[0] * (1 - second - third) + high[1] * second + high[2] * third)[within]
        return picture

    def __call__(self, u, v):
        place = (np.column_stack([u, v]) - self.low) / DOT
        top = np.array(self.picture.shape) - 2
        within = ((place >= 0) & (place <= top)).all(1)
        place = np.clip(place, 0, top)
        first = np.minimum(place.astype(int), top)
        (i, j), (a, b), p = first.T, (place - first).T, self.picture
        return np.where(within, (p[i, j] * (1 - a) + p[i + 1, j] * a) * (1 - b) + (p[i, j + 1] * (1 - a) + p[i + 1, j + 1] * a) * b, 0.0)

    def folds(self):
        """Its creases, as pairs of (u, v)."""
        return self.lines


class FlatFaces(Facets):
    """The same corners and creases, but each face between them is flat in space, however round the skin beneath it is: for bodies that are all edges and planes.
    A face with four corners that do not lie in one plane gets a faint edge across; name that edge among the creases if it is to run the other way."""

    def __init__(self, corners, creases, skin, soft=0.003):
        self.soft = soft
        names = list(corners)
        at = np.array([corners[n][:2] for n in names], float)
        lines = [(names.index(a), names.index(b)) for line in creases for a, b in zip(line, line[1:])]
        self.lines = [(tuple(at[a]), tuple(at[b])) for a, b in lines]
        made, _, faces, *_ = delaunay_2d_cdt([Vector(p) for p in at], lines, [], 0, 1e-7)
        if len(made) != len(at):
            raise ValueError("two creases cross, or two corners are one")
        self.low = at.min(0) - 6 * DOT
        size = np.ceil(np.ptp(at, 0) / DOT).astype(int) + 13
        places = skin.side(at) + self._out_of(skin, at) * np.array([corners[n][2] for n in names])[:, None] / 1000
        faces = [np.array(tuple(f)) for f in faces]
        flat = np.stack([self._drawn(at, faces, places[:, k], size) for k in range(3)], 2)
        spots = self.low + np.stack(np.meshgrid(np.arange(size[0]), np.arange(size[1]), indexing="ij"), 2).reshape(-1, 2) * DOT
        out = ((flat.reshape(-1, 3) - skin.side(spots)) * self._out_of(skin, spots)).sum(1).reshape(size)
        self.picture = np.where(self._drawn(at, faces, np.ones(len(at)), size) > 0.5, out, 0.0)
        self._soften(soft)

    def folds(self):
        """Three lines for each crease: where its rounding begins, along its crest, and where it ends. A net that lacks one meets the rounding only here and there."""
        pairs = []
        for a, b in np.array(self.lines):
            way = (b - a) / np.linalg.norm(b - a)
            aside, short = np.array((-way[1], way[0])) * self.soft * 1.3, way * self.soft * 2
            pairs += [(tuple(a + short + s * aside), tuple(b - short + s * aside)) for s in (1, 0, -1)]
        return pairs

    @staticmethod
    def _out_of(skin, at):
        _, _, x, y = skin.round_at(at[:, 0])
        return np.stack([x, y, np.zeros(len(at))], 1)
