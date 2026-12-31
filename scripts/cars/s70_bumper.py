"""The bumper of the 70 series: one bent sheet with a slot and a fog lamp in each end, caps that reach round to the wheels, and a ribbed step on top."""
import numpy as np

from panels import box, grown, panel, rounded, turned

AHEAD = (0, -1, 0)
HALF = [(0.0, -0.846), (0.30, -0.843), (0.534, -0.834), (0.620, -0.826), (0.690, -0.797), (0.868, -0.645), (0.915, -0.590), (0.945, -0.520), (0.955, -0.360)]  # from above, from its middle round to the wheel
TOP, BEND, LOW = 0.757, 0.545, 0.460  # heights; under the bend it runs back


def bent():
    """The half line from above as a smooth curve: how far along, and where that is."""
    at = np.array(HALF)
    dense = np.concatenate([[p + (q - p) * k / 12 for k in range(12)] for p, q in zip(at, at[1:])] + [[at[-1]]])
    for _ in range(12):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    return np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))]), dense


ALONG, LINE = bent()
OUT = np.gradient(LINE, ALONG, axis=0)[:, ::-1] * (1, -1)  # the way out of it


def sheet(back=lambda s, z: 0.0):
    """(along it from the middle, z). `back`: how far behind its face."""
    def skin(uv):
        s, z = np.abs(uv[:, 0]), uv[:, 1]
        place = np.column_stack([np.interp(s, ALONG, LINE[:, k]) for k in (0, 1)])
        out = np.column_stack([np.interp(s, ALONG, OUT[:, k]) for k in (0, 1)])
        place = place - out * (0.45 * np.maximum(BEND - z, 0) + back(s, z))[:, None]
        return np.column_stack([place[:, 0] * np.sign(uv[:, 0]), place[:, 1], z])
    return skin


def along(x):  # how far along it is so far from the middle
    return float(np.interp(x, LINE[:, 0], ALONG))


def fog_lamps():
    a, b = along(0.700), along(0.866)
    frame = rounded([(a, 0.592), (b, 0.614), (b, 0.716), (a, 0.711)], 0.007)
    hollow = rounded([(a + 0.017, 0.601), (a + 0.085, 0.624), (b - 0.030, 0.626), (b - 0.030, 0.703), (a + 0.017, 0.701)], [0.006, 0.05, 0.010, 0.010, 0.006])
    facing = (0.65, -0.76, 0)
    panel("fog lamp frame", "black plastic", sheet(), grown(frame, -0.0015), facing, [hollow], roll=0.003, deep=0.05, cell=0.02, mirror=True)
    slope = lambda s, z: 0.004 + 0.034 * np.clip((s - a - 0.017) / 0.09, 0, 1)  # noqa: E731
    panel("fog lamp hollow", "black plastic", sheet(slope), grown(hollow, 0.004), facing, roll=0.001, cell=0.012, mirror=True)
    middle = np.array([[b - 0.056, 0.662]])
    at, foot = sheet(lambda s, z: 0.022)(middle)[0], sheet(lambda s, z: 0.040)(middle)[0]
    for side in (1, -1):
        turn = np.array([side, 1, 1])
        spot, look = at * turn, (at - foot) * turn
        turned("fog lamp", "chrome", spot, look, [(-0.02, 0.036), (0.004, 0.036), (0.006, 0.032), (-0.002, 0.026), (-0.004, 0.0)], 40)
        turned("fog lamp cover", "clear", spot, look, [(0.003, 0.0325), (0.009, 0.020), (0.011, 0.0)], 32)
    return frame


def bumper():
    end, cap = ALONG[-1], along(0.873)
    whole = rounded([(-end + 0.03, LOW + 0.055), (-cap, LOW + 0.012), (-0.66, LOW), (0.66, LOW), (cap, LOW + 0.012), (end - 0.03, LOW + 0.055), (end - 0.03, TOP - 0.012), (-end + 0.03, TOP - 0.012)], [0.01, 0.2, 0.3, 0.3, 0.2, 0.01, 0.01, 0.01])
    slot = rounded([(-0.534, 0.664), (0.534, 0.664), (0.534, 0.706), (-0.534, 0.706)], 0.004)
    frame = fog_lamps()
    panel("bumper", "black plastic", sheet(), whole, AHEAD, [slot, frame, (frame * (-1, 1))[::-1]], roll=0.009, deep=0.06, cell=0.03, creases=(BEND,))
    panel("behind the slot", "dark", sheet(lambda s, z: 0.045), grown(slot, 0.01), AHEAD, roll=0.001, cell=0.05)
    for x in (-0.36, -0.18, 0.0, 0.18, 0.36):
        box("bar in the slot", "black plastic", (x - 0.003, -0.835, 0.660), (x + 0.003, -0.79, 0.710), 0.001)
    # The caps on its ends.
    line = rounded([(cap, 0.514), (end - 0.055, 0.522), (end - 0.030, 0.575), (end, 0.738), (cap + 0.05, 0.734), (cap, 0.726)], [0.006, 0.03, 0.05, 0.004, 0.05, 0.02])
    panel("bumper end", "black plastic", sheet(lambda s, z: -0.010 - 0.45 * np.maximum(BEND - z, 0)), line, (0.8, -0.6, 0), roll=0.004, deep=0.05, cell=0.02, mirror=True)
    # The line between the middle and the ends, and the step.
    seam = along(0.588)
    for side in (1, -1):
        for a, b in ((LOW + 0.022, BEND), (BEND, 0.742)):
            low, high = sheet(lambda s, z: 0.0008)(np.array([(side * seam, a), (side * seam, b)]))
            box("bumper joint", "dark", np.minimum(low, high) - (0.0018, 0.0012, 0), np.maximum(low, high) + (0.0018, 0.0012, 0), 0.0004)
    inner = LINE - OUT * 0.008
    inner = inner[:: 6]
    deck = rounded([*(inner * (-1, 1))[:0:-1], *inner, (0.915, -0.300), (0.70, -0.300), (0.70, -0.560), (-0.70, -0.560), (-0.70, -0.300), (-0.915, -0.300)], 0.004, 0.05)
    panel("bumper top", "black plastic", lambda uv: np.column_stack([uv, np.full(len(uv), TOP)]), deck, (0, 0, 1), roll=0.006, deep=0.02, cell=0.06)
    for k in range(7):
        for x in (-0.44, -0.22, 0.0, 0.22, 0.44):
            box("step rib", "black rubber", (x - 0.100, -0.806 + 0.020 * k, TOP - 0.002), (x + 0.100, -0.798 + 0.020 * k, TOP + 0.0035), 0.0015)
    box("number plate", "plate", (-0.186, -0.866, 0.522), (0.186, -0.856, 0.656), 0.003)
