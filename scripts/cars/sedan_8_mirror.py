"""The sedan's outside mirrors: a painted cap over a black shell, and a clear blade of light between the two. Traced from ahead on a photograph; how deep they are is judged."""
import numpy as np

from panels import keep, keep_ring, ring, rounded, smooth, sweep
from sedan_8_skin import skin, up_to

SEAM = 0.9695  # how high the cap ends
AT = np.array([0.920, 0.735, SEAM + 0.0006])  # every outline shrinks towards this point, so the seam stays level
CAP = [(0.8285, 0.968), (0.8210, 1.022), (0.8290, 1.066), (0.8420, 1.081), (0.8960, 1.082), (0.9640, 1.078), (0.9940, 1.053), (1.0210, 1.024), (1.0240, 1.008), (1.0170, 0.971)]  # (x, z), from its inner foot over the top to the outer
SHELL = [(1.0120, 0.968), (0.9950, 0.952), (0.9640, 0.941), (0.9000, 0.932), (0.8480, 0.936)]  # and the shell's lower edge back again
DEPTH = smooth([(0.0, 0.002), (0.001, 0.36), (0.014, 0.66), (0.050, 0.86), (0.092, 0.97), (0.140, 1.0), (0.160, 0.985)], 2)  # backwards, and how large it is there
COUNT = 72


def around():
    """The outline as seen from ahead, in even steps, and which of them belong to the cap."""
    line = np.array(rounded([*CAP, *SHELL], [0.004, 0.03, 0.02, 0.02, 0.05, 0.03, 0.04, 0.012, 0.012, 0.004, 0.006, 0.02, 0.03, 0.05, 0.02], 0.004))
    closed = np.vstack([line, line[:1]])
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))])
    even = np.linspace(0, along[-1], COUNT, endpoint=False)
    line = np.column_stack([np.interp(even, along, closed[:, k]) for k in range(2)])
    return line, line[:, 1] > SEAM


def mirrors():
    line, above = around()
    from_middle = line - AT[[0, 2]]

    def at(depth, size, out=0.0):  # its nose lies towards the car, its outer end is swept back
        wide = from_middle * (size + out / np.linalg.norm(from_middle, axis=1)[:, None])
        back = depth + 0.30 * np.clip(wide[:, 0], 0, None) ** 1.0 * (1 - depth / 0.160)
        return np.column_stack([AT[0] - 0.030 * (1 - size) + wide[:, 0], AT[1] + back, AT[2] + wide[:, 1]])

    every = np.ones(COUNT, bool)
    keep_ring("mirror", "satin black", [at(d, g) for d, g in DEPTH], every)
    keep_ring("mirror cap", "paint", [at(d, g, 0.0030) - (0, 0.003, 0) for d, g in DEPTH[DEPTH[:, 0] < 0.150]], above)
    rim = [at(0.160, g) + (0, back, 0) for g, back in ((0.985, 0), (0.94, -0.003), (0.90, -0.006))]
    keep_ring("mirror rim", "black plastic", rim, every, facing=1)
    keep("mirror glass", "mirror", rim[-1] + (0, 0.001, 0), [tuple(range(COUNT))], np.tile((0, 1, 0), (COUNT, 1)), True)
    # The light: from the middle of its face outwards and then back round the end.
    low = [int(np.argmin(np.linalg.norm(line - place, axis=1))) for place in ((0.9640, 0.941), (0.9950, 0.952), (1.0150, 0.969))]
    size = [0.80, 0.88, 0.93, 0.985, 0.995]
    depth = np.interp(size, DEPTH[:, 1], DEPTH[:, 0])
    ways = [at(d, g, 0.0015)[k] for d, g, k in zip(depth, size, (low[0], low[1], low[2], low[2], low[2]))]
    sweep("mirror lamp", "white lamp", smooth(np.array(ways), 3), ring(0.0050, 10, 0.55), (0, 0, 1), mirror=True)
    foot = skin(up_to([(0.770, 0.893)]))[0]
    sweep("mirror arm", "satin black", [foot + (-0.02, 0.0, -0.012), foot + (0.024, 0.004, 0.008), (0.868, 0.800, 0.938), (0.876, 0.808, 0.965)], ring(0.046, 28, 0.42), (0, 1, 0), mirror=True)
