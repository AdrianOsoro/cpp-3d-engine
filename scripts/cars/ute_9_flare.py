"""The black flares over the wheels of the rounder ute's successor: a band that rises from the paint, a fold along it, and a lip that turns in under the arch."""
import numpy as np

from panels import loft, smooth


def even(line, count=90):  # the same line in even steps, its corners a little rounded
    line = np.array(smooth(line))
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    return np.column_stack([np.interp(np.linspace(0, along[-1], count), along, line[:, k]) for k in range(2)])


def flare(side, outer, inner, middle, paint=None, split=None):
    """`side`: the skin it follows; `outer` and `inner`: its edges there, as even() gives them; `middle`: of the wheel. `paint`: how far beside each point of its
    outer edge the paint stands out of the skin, for the flare lies on it. `split`: at which point a dark line parts it in two."""
    stands = np.zeros(len(outer)) if paint is None else np.maximum(paint, 0)
    on = [np.column_stack([np.maximum(least, stands + more), np.zeros((len(outer), 2))]) for least, more in ((0.001, 0.001), (0.016, 0.009), (0.027, 0.014))]
    past = inner - outer
    lines = [side(outer) + on[0], side(outer + 0.03 * past) + on[1], side(outer + 0.48 * past) + on[2], side(inner) + (0.036, 0, 0), side(inner + 0.02 * past) + (0.030, 0, 0), side(inner + 0.03 * past) - (0.035, 0, 0)]
    for part in [slice(None)] if split is None else [slice(0, split + 1), slice(split, None)]:
        for k, (a, b) in enumerate(zip(lines, lines[1:])):
            a, b = a[part].copy(), b[part].copy()
            if part.start:
                step = (a[1] - a[0], b[1] - b[0])
                a[0] += step[0] * 0.25
                b[0] += step[1] * 0.25
            away = (a + b) / 2 - middle
            facing = np.array((1.0, 0, 0)) if k in (1, 2) else away * (0, 1, 1) * (1 if k == 0 else -1)
            loft("flare", "black plastic", a, b, 0.0012 if k in (1, 2) else 0.0, facing, across=5)
