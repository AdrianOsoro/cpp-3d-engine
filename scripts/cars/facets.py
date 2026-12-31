"""Creased faces on a smooth skin, as modern bumpers have them: corners that were measured, nearly flat faces between them, and edges a little rounded."""
import numpy as np
from mathutils import Vector
from mathutils.geometry import delaunay_2d_cdt


class Facets:
    """`corners`: name to (u, v, millimetres out of the skin). `creases`: lines of names along which an edge runs; the other edges fall where they fit best.
    `soft`: over about which way the edges are rounded. Beyond the outermost corners it is 0."""

    def __init__(self, corners, creases, soft=0.006):
        names = list(corners)
        self.at, self.out = np.array([corners[n][:2] for n in names], float), np.array([corners[n][2] for n in names], float) / 1000
        self.creases = [(names.index(a), names.index(b)) for line in creases for a, b in zip(line, line[1:])]
        made, edges, faces, *_ = delaunay_2d_cdt([Vector(p) for p in self.at], self.creases, [], 0, 1e-7)
        if len(made) != len(names):
            raise ValueError("two creases cross, or two corners are one")
        self.faces, self.edges, self.soft = np.array([tuple(f) for f in faces]), np.array([tuple(e) for e in edges]), soft

    def _flat(self, points):
        a, b, c = (self.at[self.faces[:, k]] for k in range(3))
        whole = np.cross(np.column_stack([b - a, np.zeros(len(a))]), np.column_stack([c - a, np.zeros(len(a))]))[:, 2]
        near = points[:, None] - a
        second = (near[..., 0] * (c - a)[:, 1] - near[..., 1] * (c - a)[:, 0]) / whole
        third = ((b - a)[:, 0] * near[..., 1] - (b - a)[:, 1] * near[..., 0]) / whole
        shares = np.stack([1 - second - third, second, third], 2)
        within = shares.min(2)
        best = within.argmax(1)
        row = np.arange(len(points))
        return np.where(within[row, best] > -1e-6, (shares[row, best] * self.out[self.faces[best]]).sum(1), 0.0)

    def __call__(self, u, v):
        points = np.column_stack([u, v])
        turns = np.arange(8) * np.pi / 4
        return (2 * self._flat(points) + sum(self._flat(points + self.soft * np.array([np.cos(a), np.sin(a)])) for a in turns)) / 10

    def folds(self, least=0.12):
        """The edges at which its faces meet at more than so much, as pairs of (u, v)."""
        slopes = []
        for face in self.faces:
            slopes.append(np.linalg.solve(np.column_stack([self.at[face], np.ones(3)]), self.out[face])[:2])
        found = []
        for edge in self.edges:
            beside = [slopes[i] for i, face in enumerate(self.faces) if set(edge) <= set(face)]
            if len(beside) == 2 and np.linalg.norm(beside[0] - beside[1]) > least:
                found.append((tuple(self.at[edge[0]]), tuple(self.at[edge[1]])))
        return found
