"""The skin that all cars of the 70 series share: where each spot of the body lies. All panels are cut out of these. y from the front axle, z from the road, in metres."""
import numpy as np

LEFT = (1, 0, 0)
CREASES = (0.700, 0.720, 0.980, 1.018, 1.115, 1.235)  # heights at which the sides bend sharply
RAKE = 0.014  # empty, these cars stand higher behind: all heights here are the body's own, and rise by so much per metre once it stands on its wheels
FRONT_SEAM = [(0.768, 0.475), (0.763, 0.549), (0.715, 0.716), (0.707, 0.802), (0.706, 0.956), (0.719, 1.009), (0.728, 1.119), (0.746, 1.225)]  # between wing and door
FALL = [(0.690, 0.710), (0.553, 0.545)]  # before the door the low crease runs down to the wheel
GAP = 0.0028  # each panel ends this far before the line between two
ARCH = [(0.518, 0.47), (0.458, 0.72), (0.330, 0.972), (-0.272, 0.965), (-0.405, 0.80)]  # the opening over the front wheel, from its foot at the back over the top


def table(knots, soft):
    """A line through the knots with its corners rounded off over about `soft` metres."""
    at, value = np.array(knots, float).T
    fine = np.arange(at[0] - 0.2, at[-1] + 0.2, 0.002)
    line = np.interp(fine, at, value)
    bell = np.exp(-0.5 * (np.arange(-60, 61) * 0.002 / soft) ** 2)
    line = np.convolve(np.pad(line, 60, mode="edge"), bell / bell.sum(), "valid")
    return lambda x: np.interp(x, fine, line)


# The skin -----------------------------------------------------------------------------------------------------------------------------------------------
half_wide = table([(0.40, 0.790), (0.55, 0.812), (0.700, 0.8255), (0.720, 0.834), (0.80, 0.838), (0.966, 0.845), (0.980, 0.845), (1.018, 0.828), (1.108, 0.826), (1.122, 0.832), (1.205, 0.8235), (1.232, 0.812), (1.254, 0.799), (1.77, 0.690), (1.92, 0.655)], 0.0045)
edge_high = table([(-0.80, 1.187), (-0.60, 1.208), (-0.35, 1.233), (0, 1.250), (0.35, 1.266), (0.60, 1.275), (0.9, 1.280)], 0.05)  # where bonnet and wing meet
CORNER, TOP = 0.06, 0.05  # radii: of the wings' corner seen from above, of their upper edge
NOSE, WINGS = -0.678, -0.622  # y of the foremost paint, and of the wings beside it


def narrower(y):  # the nose is a little narrower than the doors
    return 0.040 * np.clip((0.25 - y) / 0.95, 0, 1) ** 2


def above(x, soft):  # what is over nought, with a soft corner
    return soft * np.logaddexp(0, x / soft)


SHELF = 0.045  # the wing's box over the wheel begins with a sloping shelf so high


def fallen(y, z):  # the height at which the doors look as the wing does here: its low crease falls away in front of the door
    down = np.interp(y, [FALL[1][0], FALL[0][0]], [FALL[0][1] - FALL[1][1], 0.0]) * (y > 0.45)
    return z + down * np.clip((0.95 - z) / 0.12, 0, 1)


def shelf(y):  # the height of that shelf's upper bend; behind the wheel it runs down to the door
    return 1.079 - 0.050 * np.clip((y - 0.42) / 0.26, 0, 1)


def corner(z):  # the y at which the box turns from its slanting front, with the indicator in it, to the side
    return -0.435 + 0.67 * (np.clip(z, 0.78, 1.04) - 0.80)


def slant(y):  # the wing's front corner is no arc but a slanting face, from the bonnet's edge to beyond the indicator
    return 0.775 + 1.10 * (y + 0.56)


def box_wide(y, z):  # how far out the box reaches
    away = np.clip((y - 0.45) / 0.22, 0, 1)
    flank = 0.893 - 0.17 * np.maximum(corner(z) - y, 0) - 0.046 * away * away * (3 - 2 * away) + half_wide(np.minimum(fallen(y, z), 0.96)) - half_wide(0.96)
    return flank - above(flank - slant(y), 0.006)


def over_wheel(y, z, wide):  # how far the box stands out from a wing that is so wide there
    down = (shelf(y) - z) / SHELF
    return above(box_wide(y, z) - wide, 0.003) * (above(down, 0.05) - above(down - 1, 0.05))


def side(uv):  # (y, z)
    y, z = uv[:, 0], uv[:, 1]
    return np.stack([half_wide(z) - narrower(y), y, z], 1)


def wing_high(y):  # the wings' upper edge sinks at the front, as the bonnet beside it does
    part = np.clip((-0.500 - y) / 0.125, 0, 0.97)
    return edge_high(y) - 0.030 * (1 - np.sqrt(1 - part ** 2))


LEANS = table([(1.0, 0.0), (1.075, 0.0), (1.18, 0.046), (1.24, 0.066), (1.4, 0.066)], 0.010)  # above the lamps the wings' fronts lean back, as the bonnet does


def wing(uv):  # like side(), but round over the top (v goes on along the skin) and round the nose (so does u)
    u, v = uv[:, 0], uv[:, 1]
    turn = np.clip((WINGS + CORNER - u) / CORNER, 0, np.pi / 2)
    beyond = np.maximum(WINGS + CORNER - CORNER * np.pi / 2 - u, 0)
    y = np.where(turn > 0, WINGS + CORNER - CORNER * np.sin(turn), u)
    begins = wing_high(y) - TOP
    lean = np.clip((v - begins) / TOP, 0, np.pi / 2)
    z = np.where(lean > 0, begins + TOP * np.sin(lean), v)
    x = half_wide(np.minimum(fallen(y, v), begins)) - narrower(y) - TOP * (1 - np.cos(lean)) - CORNER * (1 - np.cos(turn)) - beyond
    x -= above(x - slant(y), 0.010)
    x += over_wheel(y, np.minimum(v, begins), x)
    return np.stack([x - np.maximum(v - begins - TOP * np.pi / 2, 0), y + LEANS(z) * np.clip((-0.25 - y) / 0.28, 0, 1), z], 1)


def wing_edge(y):
    return half_wide(edge_high(y) - TOP) - narrower(y) - TOP


CROWN = 0.020  # how much higher the bonnet is in its middle than at its edges
FOLD, STEEP, NOSE_ROUND = 0.100, np.radians(68), 0.050  # the bonnet folds down over the front: radius, and how steep it is then; the nose's corners from above
NOSE_WIDE = float(wing_edge(np.array([NOSE]))[0]) - 0.003


# On the bonnet stand two ridges, with a hollow between them that widens to the back. Each line: (y, x) where a ridge's top ends.
RIDGE_OUT = [(-0.56, 0.500), (0.00, 0.600), (0.33, 0.655), (0.70, 0.680)]
RIDGE_IN = [(-0.56, 0.150), (0.00, 0.235), (0.35, 0.330), (0.70, 0.400)]
RIDGE_HIGH = [(-0.56, 0.028), (0.00, 0.040), (0.35, 0.049), (0.62, 0.038)]
HOLLOW_DEEP = [(-0.56, 0.028), (0.00, 0.024), (0.35, 0.014), (0.62, 0.006)]
BESIDE, BETWEEN, AHEAD = 0.024, 0.042, 0.020  # how wide their slopes are: outside, to the hollow, at their front


def along(line, y):
    return np.interp(y, *np.array(line).T)


def step(part):  # from 0 to 1, round at both ends
    part = np.clip(part, 0, 1)
    return part * part * (3 - 2 * part)


def bonnet_top(x, y):
    across, out = np.abs(x) / wing_edge(y), np.abs(x)
    ridge = step((along(RIDGE_OUT, y) + BESIDE - out) / BESIDE) * along(RIDGE_HIGH, y)
    hollow = step((along(RIDGE_IN, y) - out) / BETWEEN) * along(HOLLOW_DEEP, y)
    begins = step((y - fold_starts(x) - 0.002) / AHEAD)
    return edge_high(y) + CROWN * (1 - across ** 2) + (ridge - hollow) * begins


def bonnet_bends():
    """The lines along which its top bends, for both sides: rows close enough beside each other that no other point of the mesh falls into a slope."""
    lines = []
    for line, slope in ((RIDGE_OUT, BESIDE), (RIDGE_IN, -BETWEEN)):
        for off in np.linspace(0, slope, 1 + round(abs(slope) / 0.0065)):
            at = [(x + off, y) for y, x in line]
            at[0] = (at[0][0], -0.525)
            at[-1] = (at[-1][0], 0.59)
            lines += list(zip(at, at[1:]))
    for off in np.linspace(0.002, 0.002 + AHEAD, 4):
        xs = np.linspace(0.11, 0.52, 5)
        at = [(x, float(fold_starts(np.array([x]))[0]) + off) for x in xs]
        lines += list(zip(at, at[1:]))
    return lines + [tuple((-x, y) for x, y in line) for line in lines]


def nose_back(x):  # how far the nose's corner lies behind its middle
    part = np.clip((np.abs(x) - (NOSE_WIDE - NOSE_ROUND)) / NOSE_ROUND, 0, 0.985)
    return NOSE_ROUND * (1 - np.sqrt(1 - part ** 2)) + 0.022 * (x / 0.7) ** 2


def fold_starts(x):
    return NOSE + nose_back(x) + 0.134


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


SCREEN_LOW, SCREEN_HIGH = np.array([0.63, 1.285]), np.array([1.103, 1.800])  # y, z


def screen(uv):  # (x, 0 to 1 upwards)
    at = SCREEN_LOW + uv[:, 1:] * (SCREEN_HIGH - SCREEN_LOW)
    return np.stack([uv[:, 0], at[:, 0] + 0.045 * (uv[:, 0] / 0.7) ** 2, at[:, 1]], 1)


def roof(uv, back=2.785):  # (x, y), both go on along the skin where it rolls over. `back`: where it ends
    x, y = uv[:, 0], uv[:, 1]
    rim, r = 0.600, 0.095
    ahead = y - 0.040 * (np.minimum(np.abs(x), 0.7) / 0.7) ** 2  # its front edge is bent as the windscreen is
    turn = np.clip((np.abs(x) - rim) / r, 0, 1.4)
    out = np.where(turn > 0, rim + r * np.sin(turn), np.abs(x))
    high = 1.898 - 0.012 * (np.minimum(np.abs(x), rim) / rim) ** 2
    ends = 0.052 * np.clip((1.55 - ahead) / 0.40, 0, 1.3) ** 2 + 0.035 * np.clip((1.13 - ahead) / 0.065, 0, 1) ** 2
    ends += 0.030 * np.clip((y - back + 0.30) / 0.25, 0, 1) ** 2 + 0.080 * np.clip((y - back + 0.075) / 0.075, 0, 1) ** 2
    high -= ((r * (1 - np.cos(turn))) ** 3 + ends ** 3) ** (1 / 3)  # at its corners it rounds both ways at once, no deeper than on either side
    ribs = sum(np.exp(-((np.abs(x) - a) / 0.012) ** 2) for a in (0.12, 0.36)) * 0.005 * np.clip((y - 1.45) / 0.1, 0, 1) * np.clip((back - 0.185 - y) / 0.1, 0, 1)
    return np.stack([out * np.sign(x), y, high + ribs], 1)
