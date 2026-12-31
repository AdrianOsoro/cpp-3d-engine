"""Hollows pressed into the metal of a panel."""
import numpy as np

from panels import grown, inside
from round_skin import smooth


class Pressed:
    """The surface `skin` with a flat hollow in it, inside `outline`: `deep`, reached over `slope` from its edge. `into`: which way it is pressed."""

    def __init__(self, skin, outline, deep, slope, into):
        self.skin, self.outline, self.deep, self.slope, self.into = skin, np.asarray(outline), deep, slope, np.asarray(into, float)

    def _from_edge(self, points):  # how far within the outline, 0 beyond it
        a, b = self.outline[None], np.roll(self.outline, -1, 0)[None]
        along = np.clip(((points[:, None] - a) * (b - a)).sum(2) / np.maximum(((b - a) ** 2).sum(2), 1e-12), 0, 1)
        return np.linalg.norm(points[:, None] - a - along[..., None] * (b - a), axis=2).min(1) * inside(points, self.outline)

    def __call__(self, uv):
        return self.skin(uv) + np.outer(self.deep * smooth(self._from_edge(uv) / self.slope), self.into)

    def folds(self):
        """Along these lines the metal bends, for panel()."""
        rings = [self.outline, grown(self.outline, -self.slope / 2), grown(self.outline, -self.slope)]
        return [(a, b) for ring in rings for a, b in zip(ring, np.roll(ring, -1, 0)) if np.linalg.norm(b - a) > 0.002]
