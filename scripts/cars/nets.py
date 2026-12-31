"""Smooth surfaces for car bodies whose cross-section changes along the car: a net of places that is rounded off in both directions, and a lid that has to
meet its neighbours all round."""
import numpy as np


def bell(values, sigma, step, axis=0):
    """Evens out a row of values, or many side by side. Its ends stay about where they are."""
    many = max(1, int(3 * sigma / step))
    weight = np.exp(-0.5 * (np.arange(-many, many + 1) * step / sigma) ** 2)
    weight /= weight.sum()
    values = np.moveaxis(np.asarray(values, float), axis, 0)
    first, last = values[:1], values[-1:]
    k = np.arange(many, 0, -1).reshape(-1, *[1] * (values.ndim - 1))
    ahead, behind = first + (first - values[1:2]) * k, last + (last - values[-2:-1]) * k[::-1]
    long = np.concatenate([ahead, values, behind])
    out = sum(w * long[i:i + len(values)] for i, w in enumerate(weight))
    return np.moveaxis(out, 0, axis)


class Net:
    """Places on an even grid over (u, v), and between them a cubic B-spline: neither its direction nor its bend ever jumps."""

    def __init__(self, u0, v0, step, places):
        self.low, self.step, self.places = np.array([u0, v0]), step, np.asarray(places, float)

    def __call__(self, uv):
        at = (np.asarray(uv, float) - self.low) / self.step
        most = np.array(self.places.shape[:2]) - 3
        whole = np.clip(np.floor(at).astype(int), 1, most)
        t = at - whole
        weights = [np.stack([(1 - t) ** 3, 3 * t ** 3 - 6 * t ** 2 + 4, -3 * t ** 3 + 3 * t ** 2 + 3 * t + 1, t ** 3], 2) / 6][0]
        out = 0
        for i in range(4):
            for k in range(4):
                out = out + (weights[:, 0, i] * weights[:, 1, k])[:, None] * self.places[whole[:, 0] + i - 1, whole[:, 1] + k - 1]
        return out


def sections(stations, u, along, wide, crisp, begins):
    """The net's rows. `stations`: (u, [(inwards, height), ...]), all with equally many places, which mean the same everywhere (the foot, the belt, the edge
    of the roof ...). Up to the height `begins` v is the height, and from there the way along the section. `wide` and `crisp`: how far it is evened out along
    the car and up it. Gives (inwards, height) for each u and v."""
    at = np.array([s[0] for s in stations], float)
    marks = np.array([s[1] for s in stations], float)  # station, place, (inwards, height)
    fine = np.arange(u[0], u[-1] + 1e-9, 0.01)
    rows = np.stack([[np.interp(fine, at, marks[:, i, k]) for k in (0, 1)] for i in range(marks.shape[1])], 0)  # place, two, u
    rows = bell(rows, wide, 0.01, 2)
    out = np.empty((len(u), len(along), 2))
    for j, one in enumerate(u):
        line = np.array([[np.interp(one, fine, rows[i, k]) for k in (0, 1)] for i in range(len(rows))])
        dense = np.concatenate([[a + (b - a) * t for t in np.linspace(0, 1, 24, endpoint=False)] for a, b in zip(line, line[1:])] + [line[-1:]])
        way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
        v = np.where(dense[:, 1] < begins, dense[:, 1], begins + way - np.interp(begins, dense[:, 1], way))
        beyond = np.clip(along - v[-1], 0, None)[:, None] * (dense[-1] - dense[-2]) / (v[-1] - v[-2])
        out[j] = np.stack([np.interp(along, v, dense[:, k]) for k in (0, 1)], 1) + beyond
    return bell(out, crisp, along[1] - along[0], 1)


def tied(free, edge, over=0.13, power=2.2):
    """A lid as a height over (x, y), the same to both sides: `free(x, y)` in its middle, and drawn to the line `edge` (places in space) near it, which it
    meets exactly. How far it is drawn is a mean over all of the edge, in which what is near weighs most: by the nearest place alone it would jump, and so have
    a dent, behind every corner of the edge."""
    edge = np.asarray(edge, float)
    far_on = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(edge, axis=0), axis=1))])
    edge = np.stack([np.interp(np.arange(0, far_on[-1], 0.006), far_on, edge[:, k]) for k in range(3)], 1)
    middles, long = (edge[1:] + edge[:-1]) / 2, np.linalg.norm(np.diff(edge[:, :2], axis=0), axis=1)
    needs = middles[:, 2] - free(middles[:, 0], middles[:, 1])

    def lid(uv):
        x, y = np.abs(uv[:, 0]), uv[:, 1]
        a, b = edge[:-1, :2], edge[1:, :2]
        p = np.stack([x, y], 1)[:, None]
        along = np.clip(((p - a) * (b - a)).sum(2) / ((b - a) ** 2).sum(1), 0, 1)
        far = np.linalg.norm(p - a - along[..., None] * (b - a), axis=2)
        weight = long / (far ** 2 + 1e-8) ** 2
        drawn = (weight @ needs) / weight.sum(1)
        return np.stack([uv[:, 0], y, free(x, y) + drawn * np.clip(1 - far.min(1) / over, 0, 1) ** power], 1)
    return lid
