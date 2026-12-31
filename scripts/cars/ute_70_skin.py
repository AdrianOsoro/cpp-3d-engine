"""The skin of ute_70.py: where each spot of its body lies. All panels are cut out of these. y from the front axle, z from the road, in metres."""
import numpy as np

LEFT = (1, 0, 0)
CREASES = (0.63, 0.992, 1.265)  # heights at which the sides bend sharply
GAP = 0.0028  # each panel ends this far before the line between two
ARCH = [(0.50, 0.47), (0.44, 0.70), (0.27, 0.865), (-0.24, 0.865), (-0.38, 0.74), (-0.42, 0.60)]


def table(knots, soft):
    """A line through the knots with its corners rounded off over about `soft` metres."""
    at, value = np.array(knots, float).T
    fine = np.arange(at[0] - 0.2, at[-1] + 0.2, 0.002)
    line = np.interp(fine, at, value)
    bell = np.exp(-0.5 * (np.arange(-60, 61) * 0.002 / soft) ** 2)
    line = np.convolve(np.pad(line, 60, mode="edge"), bell / bell.sum(), "valid")
    return lambda x: np.interp(x, fine, line)


# The skin -----------------------------------------------------------------------------------------------------------------------------------------------
half_wide = table([(0.40, 0.790), (0.55, 0.812), (0.62, 0.826), (0.64, 0.829), (0.80, 0.838), (0.966, 0.845), (0.986, 0.845), (0.998, 0.828), (1.12, 0.826), (1.235, 0.818), (1.262, 0.812), (1.285, 0.799), (1.80, 0.690), (1.95, 0.655)], 0.0045)
edge_high = table([(-0.80, 1.183), (-0.60, 1.203), (0, 1.246), (0.60, 1.272), (0.9, 1.280)], 0.05)  # where bonnet and wing meet
CORNER, TOP = 0.10, 0.05  # radii: of the wings' corner seen from above, of their upper edge
NOSE, WINGS, CAB_BACK = -0.72, -0.665, 2.77  # y of the foremost paint, of the wings beside it, and of the cab's back


def narrower(y):  # the nose is a little narrower than the doors
    return 0.045 * np.clip((0.25 - y) / 0.95, 0, 1) ** 2


def over_wheel(y, z):  # the wing swells out over the wheel
    far = np.maximum(np.abs(y - 0.02) / 0.62, np.maximum(np.abs(y - 0.02) * 0.62 + (z - 0.45) * 0.80, z - 0.45) / 0.555)
    return 0.013 / (1 + np.exp((far - 1) / 0.012)) * np.clip((0.69 - y) / 0.05, 0, 1)


def side(uv):  # (y, z)
    y, z = uv[:, 0], uv[:, 1]
    return np.stack([half_wide(z) - narrower(y), y, z], 1)


def wing_high(y):  # the wings' upper edge sinks at the front, as the bonnet beside it does
    part = np.clip((-0.530 - y) / 0.125, 0, 0.97)
    return edge_high(y) - 0.085 * (1 - np.sqrt(1 - part ** 2))


def wing(uv):  # like side(), but round over the top (v goes on along the skin) and round the nose (so does u)
    u, v = uv[:, 0], uv[:, 1]
    turn = np.clip((WINGS + CORNER - u) / CORNER, 0, np.pi / 2)
    beyond = np.maximum(WINGS + CORNER - CORNER * np.pi / 2 - u, 0)
    y = np.where(turn > 0, WINGS + CORNER - CORNER * np.sin(turn), u)
    begins = wing_high(y) - TOP
    lean = np.clip((v - begins) / TOP, 0, np.pi / 2)
    z = np.where(lean > 0, begins + TOP * np.sin(lean), v)
    x = half_wide(np.minimum(v, begins)) + over_wheel(y, np.minimum(v, begins)) - narrower(y) - TOP * (1 - np.cos(lean)) - CORNER * (1 - np.cos(turn)) - beyond
    return np.stack([x - np.maximum(v - begins - TOP * np.pi / 2, 0), y, z], 1)


def wing_edge(y):
    return half_wide(edge_high(y) - TOP) - narrower(y) - TOP


FOLD, STEEP, NOSE_ROUND = 0.085, np.radians(74), 0.085  # the bonnet folds down over the front: radius, and how steep it is then; the nose's corners from above
NOSE_WIDE = float(wing_edge(np.array([NOSE]))[0]) - 0.003


def bonnet_top(x, y):
    across = np.abs(x) / wing_edge(y)
    grows = np.clip((y + 0.62) / 0.16, 0, 1)
    raised = 0.40 + 0.13 * np.clip((y + 0.7) / 1.3, 0, 1)  # a raised field that grows wider to the back, with a hollow along its middle
    field = 1 / (1 + np.exp((np.abs(x) - raised) / 0.010))
    hollow = 1 / (1 + np.exp((np.abs(x) - 0.17 - 0.05 * np.clip((y + 0.5) / 1.1, 0, 1)) / 0.012)) * np.clip((y + 0.52) / 0.12, 0, 1)
    return edge_high(y) + 0.020 * (1 - across ** 2) + 0.021 * field * grows - 0.013 * hollow


def nose_back(x):  # how far the nose's corner lies behind its middle
    part = np.clip((np.abs(x) - (NOSE_WIDE - NOSE_ROUND)) / NOSE_ROUND, 0, 0.985)
    return NOSE_ROUND * (1 - np.sqrt(1 - part ** 2)) + 0.022 * (x / 0.7) ** 2


def fold_starts(x):
    return NOSE + nose_back(x) + 0.101


def bonnet(uv):  # (x, y), and over the fold y goes on along the skin
    x, v = uv[:, 0], uv[:, 1]
    starts = fold_starts(x)
    turn = np.clip((starts - v) / FOLD, 0, STEEP)
    on = np.maximum(starts - v - FOLD * STEEP, 0)
    y = np.where(turn > 0, starts - FOLD * np.sin(turn) - on * np.cos(STEEP), v)
    return np.stack([x, y, bonnet_top(x, np.maximum(v, starts)) - FOLD * (1 - np.cos(turn)) - on * np.sin(STEEP)], 1)


def bonnet_down_to(x, z):  # the v at which the fold has come down to this height
    return fold_starts(x) - FOLD * STEEP - (bonnet_top(x, fold_starts(x)) - FOLD * (1 - np.cos(STEEP)) - z) / np.sin(STEEP)


def front(back=0.0):  # (along the skin to the side, z): the upright front, round at its corners
    def skin(uv):
        s, z = uv[:, 0], uv[:, 1]
        turn = np.clip((np.abs(s) - (NOSE_WIDE - NOSE_ROUND)) / NOSE_ROUND, 0, np.pi / 2)
        on = np.maximum(np.abs(s) - (NOSE_WIDE - NOSE_ROUND) - NOSE_ROUND * np.pi / 2, 0)
        x = np.where(turn > 0, NOSE_WIDE - NOSE_ROUND + NOSE_ROUND * np.sin(turn), np.abs(s)) * np.sign(s)
        y = NOSE + back + NOSE_ROUND * (1 - np.cos(turn)) + on + 0.022 * (x / 0.7) ** 2 - 0.10 * (z - 0.95) ** 2
        return np.stack([x, y, z], 1)
    return skin


SCREEN_LOW, SCREEN_HIGH = np.array([0.63, 1.285]), np.array([1.135, 1.835])  # y, z


def screen(uv):  # (x, 0 to 1 upwards)
    at = SCREEN_LOW + uv[:, 1:] * (SCREEN_HIGH - SCREEN_LOW)
    return np.stack([uv[:, 0], at[:, 0] + 0.045 * (uv[:, 0] / 0.7) ** 2, at[:, 1]], 1)


def roof(uv):  # (x, y), both go on along the skin where it rolls over
    x, y = uv[:, 0], uv[:, 1]
    rim, r = 0.615, 0.075
    turn = np.clip((np.abs(x) - rim) / r, 0, 1.4)
    out = np.where(turn > 0, rim + r * np.sin(turn), np.abs(x))
    high = 1.925 - 0.018 * (np.minimum(np.abs(x), rim) / rim) ** 2 - r * (1 - np.cos(turn))
    high -= 0.066 * np.clip((1.42 - y) / 0.30, 0, 1) ** 2 + 0.050 * np.clip((y - 2.52) / 0.27, 0, 1) ** 2
    ribs = sum(np.exp(-((np.abs(x) - a) / 0.012) ** 2) for a in (0.12, 0.36)) * 0.005 * np.clip((y - 1.45) / 0.1, 0, 1) * np.clip((2.6 - y) / 0.1, 0, 1)
    return np.stack([out * np.sign(x), y, high + ribs], 1)


def rear_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    r = 0.07
    turn = np.clip((u - (CAB_BACK - r)) / r, 0, np.pi / 2)
    beyond = np.maximum(u - (CAB_BACK - r) - r * np.pi / 2, 0)
    y = np.where(turn > 0, CAB_BACK - r + r * np.sin(turn), u)
    return np.stack([half_wide(z) - r * (1 - np.cos(turn)) - beyond, y, z], 1)


def back_wall(uv):  # (x, z)
    ribs = 0.006 * np.exp(-(((uv[:, 1] - 1.08) / 0.03) ** 2)) + 0.006 * np.exp(-(((uv[:, 1] - 0.95) / 0.03) ** 2))
    return np.stack([uv[:, 0], CAB_BACK + 0.001 + ribs, uv[:, 1]], 1)
