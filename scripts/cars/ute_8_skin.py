"""The skin of a rounder ute, the eighth of its line: one surface that goes round the whole car, from the middle of the nose along the side to the middle of
the tail. All panels are cut out of it. Its measures were read off photographs whose cameras were worked out from the wheels, to about 2 cm.

u goes along the line round the car as seen from above; at the sides it is y, metres behind the front axle. v is the height, and goes on along the skin
where the wing rolls over towards the bonnet."""
import numpy as np

from s70_skin import table

GAP = 0.0026  # each panel ends this far before the line between two
AXLES, TYRE, WIDE, RIM = 3.085, 0.388, 0.262, 0.2385
HALF = 0.905  # of the width, without the swelling over the wheels
NOSE, TAIL = -0.985, 4.170


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


# The line round the car -----------------------------------------------------------------------------------------------------------------------------------
def line_round():
    half = np.array([(0, NOSE), (0.30, -0.958), (0.55, -0.885), (0.72, -0.795), (0.825, -0.685), (0.878, -0.55), (0.900, -0.42), (HALF, -0.30), (HALF, 3.60), (0.898, 3.95), (0.882, 4.06), (0.835, 4.135), (0.75, 4.155), (0.40, 4.167), (0, TAIL)])
    whole = np.concatenate([half[3:0:-1] * (-1, 1), half, half[-2:-5:-1] * (-1, 1)])
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(whole, axis=0), axis=1))])
    fine = np.arange(0, along[-1], 0.002)
    dense = np.stack([np.interp(fine, along, whole[:, k]) for k in (0, 1)], 1)
    bell = np.exp(-0.5 * (np.arange(-60, 61) * 0.002 / 0.035) ** 2)
    dense = np.stack([np.convolve(np.pad(dense[:, k], 60, mode="edge"), bell / bell.sum(), "valid") for k in (0, 1)], 1)
    first, last = int(np.argmin(np.abs(dense[:len(dense) // 3, 0]))), 2 * len(dense) // 3 + int(np.argmin(np.abs(dense[2 * len(dense) // 3:, 0])))
    dense = dense[first:last + 1]
    side = int(np.argmin(np.abs(dense[:, 1])))  # there u is y
    u = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
    way = np.gradient(dense, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    return u - u[side] + dense[side, 1], dense, np.stack([way[:, 1], -way[:, 0]], 1)


U, LINE, OUT = line_round()
AHEAD, BEHIND = float(U[0]), float(U[-1])  # u in the middle of the nose, and of the tail


def round_at(u):
    return tuple(np.interp(u, U, column) for column in (LINE[:, 0], LINE[:, 1], OUT[:, 0], OUT[:, 1]))


def u_at(x):  # on the nose: where the line is so far from the middle
    front = U < 0
    return np.interp(np.abs(x), LINE[front, 0], U[front])


def u_behind(x):  # and on the tail
    back = U > 3.7
    return np.interp(-np.abs(x), -LINE[back, 0], U[back])


# How far the skin lies within that line, by height --------------------------------------------------------------------------------------------------------
SIDE = table([(0.42, 0.055), (0.50, 0.034), (0.56, 0.020), (0.70, 0.008), (0.85, 0.0), (1.00, 0.004), (1.14, 0.014), (1.22, 0.030), (1.275, 0.052), (1.31, 0.077), (1.50, 0.146), (1.70, 0.234), (1.78, 0.275)], 0.018)
FRONT = table([(0.40, 0.13), (0.46, 0.075), (0.50, 0.050), (0.575, 0.012), (0.62, 0.0), (0.88, 0.0), (0.925, 0.012), (0.955, 0.050), (0.99, 0.064), (1.08, 0.080), (1.16, 0.095), (1.30, 0.13)], 0.010)
REAR = table([(0.40, 0.03), (0.80, 0.010), (0.90, 0.0), (1.20, 0.0), (1.33, 0.014)], 0.02)
SHOULDER = table([(-0.60, 1.42), (-0.47, 1.30), (-0.36, 1.19), (-0.30, 1.166), (-0.20, 1.173), (-0.10, 1.186), (0.05, 1.220), (0.15, 1.254), (0.245, 1.298), (0.35, 1.332), (0.60, 1.36)], 0.02)  # height of the wing where it has rolled over
ROLL = 0.09


def swell(u, v):  # over the wheels
    far = np.minimum(np.hypot(u + 0.02, v - 0.42), np.hypot(u - AXLES, v - 0.42))
    return 0.022 * smooth((0.68 - far) / 0.15)


def within(u, v):
    nose, tail = smooth((-0.10 - u) / 0.42), smooth((u - 3.92) / 0.22)
    return SIDE(v) * (1 - nose) * (1 - tail) + FRONT(v) * nose + REAR(v) * tail - swell(u, v)


def side(uv):
    u, v = uv[:, 0], uv[:, 1]
    x, y, nx, ny = round_at(u)
    by = within(u, v)
    return np.stack([x - nx * by, y - ny * by, v], 1)


def wing(uv):  # the same, rolled over at the top
    u, v = uv[:, 0], uv[:, 1]
    x, y, nx, ny = round_at(u)
    begins = SHOULDER(u) - ROLL
    lean = np.clip((v - begins) / ROLL, 0, np.pi / 2)
    on = np.maximum(v - begins - ROLL * np.pi / 2, 0)
    by = within(u, np.minimum(v, begins)) + ROLL * (1 - np.cos(lean)) + on
    return np.stack([x - nx * by, y - ny * by, np.where(lean > 0, begins + ROLL * np.sin(lean) + 0.12 * on, v)], 1)


def nose(back=0.0):  # (x to both sides, z): what is cut out of the front as seen from ahead
    def skin(uv):
        at = side(np.column_stack([u_at(uv[:, 0]), uv[:, 1]]))
        return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))]) + (0, back, 0)
    return skin


def tail(back=0.0):  # and the same behind
    def skin(uv):
        at = side(np.column_stack([u_behind(uv[:, 0]), uv[:, 1]]))
        return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))]) + (0, back, 0)
    return skin


# Windscreen and roof --------------------------------------------------------------------------------------------------------------------------------------
def rim(t):  # half the width of the windscreen, from its foot to its top
    return 0.752 + (0.664 - 0.752) * t + 0.012 * np.sin(np.pi * t)


def screen(uv):  # (x, 0 to 1 upwards)
    x, t = uv[:, 0], uv[:, 1]
    part = (x / rim(t)) ** 2
    low, high = np.array([0.125, 1.285]), np.array([0.735, 1.700])
    y = low[0] + (high[0] - low[0]) * t + (0.245 + (0.120 - 0.245) * t) * part
    z = low[1] + (high[1] - low[1]) * t + 0.022 * np.sin(np.pi * t) + (0.045 + (-0.018 - 0.045) * t) * part
    return np.stack([x, y, z], 1)


ROOF = table([(0.60, 1.665), (0.735, 1.706), (0.90, 1.746), (1.15, 1.783), (1.55, 1.812), (2.00, 1.812), (2.25, 1.795), (2.40, 1.772), (2.50, 1.742)], 0.06)
ROOF_RIM, ROOF_ROLL = 0.555, 0.105


def roof(uv):  # (x, y); x goes on along the skin where it rolls over to the doors
    x, y = uv[:, 0], uv[:, 1]
    turn = np.clip((np.abs(x) - ROOF_RIM) / ROOF_ROLL, 0, 1.15)
    out = np.where(turn > 0, ROOF_RIM + ROOF_ROLL * np.sin(turn), np.abs(x))
    return np.stack([out * np.sign(x), y, ROOF(y) - 0.016 * (np.minimum(np.abs(x), ROOF_RIM) / ROOF_RIM) ** 2 - ROOF_ROLL * (1 - np.cos(turn))], 1)


# The bonnet, which has to meet the wings, the lamps and the frame of the grille ---------------------------------------------------------------------------
WING_TOP = table([(-1.0, 1.090), (-0.80, 1.108), (-0.60, 1.126), (-0.47, 1.134), (-0.36, 1.146), (-0.30, 1.161), (-0.20, 1.194), (-0.10, 1.2255), (0.05, 1.271), (0.15, 1.320), (0.245, 1.385)], 0.012)  # v of the line between bonnet and wing, and of the lamps' upper edge
FRAME = [(0.0, 1.150), (0.355, 1.150), (0.412, 1.160), (0.455, 1.110)]  # the upper edge of the frame, (x, z)
MIDDLE = table([(-0.95, 1.112), (-0.83, 1.152), (-0.58, 1.206), (-0.34, 1.243), (0.0, 1.276), (0.30, 1.300)], 0.05)


def bonnet_edge():
    """From the foot of the windscreen along wing, lamp and frame to the middle of the nose: places on the skin."""
    lamp_ends = float(u_at(0.505))
    u = np.concatenate([np.linspace(0.245, -0.30, 34), np.linspace(-0.32, lamp_ends, 30)])
    beside = wing(np.column_stack([u, WING_TOP(u)]))
    ahead = nose(-0.004)(np.array(FRAME[2::-1]))
    middle = np.linspace(ahead[1], ahead[2], 12)[1:]
    return np.concatenate([beside, ahead[:2], middle])


EDGE = bonnet_edge()


def bonnet(uv):  # (x, y)
    x, y = np.abs(uv[:, 0]), uv[:, 1]

    def free(x, y):  # as it would be without its edge
        field = 1 / (1 + np.exp((x - 0.43 - 0.17 * np.clip((y + 0.9) / 0.95, 0, 1)) / 0.022))
        return MIDDLE(y) - np.maximum(MIDDLE(y) - SHOULDER(np.maximum(y, -0.32)), -0.03) * (x / 0.79) ** 2.6 + 0.012 * field

    a, b = EDGE[:-1, :2], EDGE[1:, :2]
    p = np.stack([x, y], 1)[:, None]
    along = np.clip(((p - a) * (b - a)).sum(2) / ((b - a) ** 2).sum(1), 0, 1)
    far = np.linalg.norm(p - a - along[..., None] * (b - a), axis=2)
    k = far.argmin(1)
    row = np.arange(len(k))
    part = along[row, k]
    lies = EDGE[k] * (1 - part)[:, None] + EDGE[k + 1] * part[:, None]
    needs = lies[:, 2] - free(lies[:, 0], lies[:, 1])
    return np.stack([uv[:, 0], y, free(x, y) + needs * np.clip(1 - far[row, k] / 0.13, 0, 1) ** 2.2], 1)
