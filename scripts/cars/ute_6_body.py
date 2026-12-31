"""The square-nosed ute behind its nose: doors, windscreen, roof, the cab's back, mirrors and steps."""
import numpy as np

from cab import LEFT, aerial, cowl, handle, lock, mirrors, mud_flap, panes, running_board, wipers
from cabin import window
from panels import box, grown, loft, panel, rounded, sweep
from s70_skin import table
from ute_6_nose import DOOR
from ute_6_skin import GAP, roof, screen, side, wing

TOP = [(0.872, 1.498), (1.005, 1.580), (1.139, 1.644), (1.275, 1.690), (1.412, 1.716), (1.578, 1.733), (1.753, 1.743)]  # the front door's upper edge
BACK = [(2.110, 1.753), (2.400, 1.750), (2.535, 1.732), (2.584, 1.632), (2.602, 1.507), (2.611, 1.369), (2.611, 1.234), (2.602, 1.072), (2.589, 0.854), (2.574, 0.716), (2.548, 0.600), (2.436, 0.540)]  # the rear one's upper and hind edge
BETWEEN = [(1.756, 0.528), (1.732, 0.706), (1.720, 0.895), (1.716, 1.107), (1.726, 1.304), (1.753, 1.743)]
FRONT_GLASS = rounded([(0.856, 1.430), (1.004, 1.529), (1.138, 1.592), (1.274, 1.640), (1.411, 1.670), (1.548, 1.687), (1.657, 1.695), (1.618, 1.310), (0.866, 1.279)], [0.02, 0.4, 0.4, 0.4, 0.4, 0.4, 0.018, 0.018, 0.02])
REAR_GLASS = rounded([(1.844, 1.706), (2.109, 1.713), (2.478, 1.702), (2.501, 1.587), (2.493, 1.462), (2.470, 1.410), (2.396, 1.366), (2.295, 1.338), (1.819, 1.319)], [0.018, 0.5, 0.03, 0.4, 0.2, 0.08, 0.12, 0.3, 0.018])


def doors():
    front = rounded([*DOOR, *TOP, *BETWEEN[-2::-1]], [0.05, 0.12, 0.4, 0.4, 0.4, 0.4, 0.2, 0.12, *[0.4] * 6, 0.008, *[0.4] * 4, 0.008])
    rear = rounded([*BETWEEN, *BACK], [0.008, *[0.4] * 4, 0.008, 0.5, 0.5, 0.05, 0.2, *[0.4] * 6, 0.09, 0.03])
    for name, line, hole in (("front door", front, FRONT_GLASS), ("rear door", rear, REAR_GLASS)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], cell=0.013, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.012)
    # The broad post between the windows is black, and so is the foot of the mirror.
    for line in ([(1.6225, 1.316), (1.7240, 1.320), (1.7495, 1.712), (1.6610, 1.706)], [(1.7300, 1.320), (1.8150, 1.324), (1.8400, 1.716), (1.7565, 1.712)]):
        panel("black post", "gloss black", side, rounded(line, 0.006), LEFT, roll=0.002, deep=0.004, sunk=-0.0012, cell=0.03, mirror=True)
    panel("rear window bar", "black rubber", side, rounded([(2.392, 1.376), (2.412, 1.386), (2.440, 1.694), (2.420, 1.696)], 0.004), LEFT, roll=0.002, sunk=0.004, mirror=True)
    panel("mirror foot", "black plastic", side, rounded([(0.752, 1.285), (0.760, 1.350), (0.850, 1.424), (0.861, 1.283)], 0.012), LEFT, roll=0.003, deep=0.006, sunk=-0.0015, mirror=True)
    belt = np.array([(0.86, 1.270), (1.62, 1.301), (1.82, 1.310), (2.30, 1.330)])
    ys = np.linspace(0.86, 2.30, 40)
    sweep("belt", "gloss black", side(np.column_stack([ys, np.interp(ys, *belt.T)])) + (0.001, 0, 0), [(-0.006, -0.004), (0.006, -0.004), (0.006, 0.004), (-0.006, 0.004)], LEFT, mirror=True)
    for y, z in ((1.513, 1.146), (2.400, 1.174)):
        handle(side, y, z, "paint")
    lock(side, 1.420, 1.146, "satin")


CAB = table([(0.45, 2.690), (1.00, 2.722), (1.39, 2.752), (1.745, 2.715)], 0.05)  # where the cab ends, by height
ROUND, CORNER = 0.060, 1.745  # how round its hind corners are, and how high they reach


def hind_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    ends = CAB(z) - ROUND
    turn = np.clip((u - ends) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - ends - ROUND * np.pi / 2, 0)
    at = side(np.column_stack([np.minimum(u, ends), z]))
    return np.stack([at[:, 0] - ROUND * (1 - np.cos(turn)) - beyond, np.where(turn > 0, ends + ROUND * np.sin(turn), u), z], 1)


HIND = 2.668  # where the roof ends


def windscreen():
    panes(screen)
    # The posts beside it, from the wing up into the roof's edge.
    wide = roof.fold - 0.012
    up, back = np.linspace(0, 1, 26), np.linspace(1.26, HIND - 0.10, 36)
    bend = np.linspace(0, np.pi / 2, 14)
    turn = np.concatenate([np.column_stack([wide - 0.06 + 0.06 * np.cos(bend), HIND - 0.06 + 0.06 * np.sin(bend)]), np.column_stack([np.linspace(wide - 0.08, wide - 0.24, 10), np.full(10, HIND)])])  # round the cab's hind corner
    inner = np.concatenate([screen(np.column_stack([screen.rim(up) + 0.001, up])), roof(np.column_stack([np.full(36, wide), back])), roof(turn)])
    door = table([DOOR[-1], *TOP, *BACK[:3]], 0.02)
    y = np.concatenate([np.linspace(0.731, 1.300, 26), np.linspace(1.320, 2.500, 36)])
    outer = side(np.column_stack([y, door(y) + GAP]))
    outer = np.concatenate([outer, hind_corner(np.column_stack([np.linspace(2.545, 2.950, 24), np.linspace(1.736, CORNER, 24)]))])
    loft("front post", "paint", outer, inner, 0.010, (0.8, -0.4, 0.5))
    # The door goes on straight up where the wing already rolls inwards: a small gusset closes the corner between the two and the post.
    high = np.linspace(1.265, 1.372, 12)
    fore = np.interp(high, [z for _, z in DOOR[-2:]], [y for y, _ in DOOR[-2:]]) - GAP
    loft("post's foot", "paint", side(np.column_stack([fore, high])), wing(np.column_stack([fore - 0.012, np.linspace(1.265, 1.412, 12)])) - (0.001, 0, 0.001), 0.0, (0.6, -0.6, 0.5))
    cowl(screen, 0.70, 0.225, 0.14, 1.300)
    wipers(screen, (0.42, -0.14))
    box("eye behind the glass", "black plastic", (-0.075, 1.150, 1.640), (0.075, 1.29, 1.700), 0.015)


def top():
    fold = roof.fold
    lead = [(x, float(screen(np.array([(min(abs(x), 0.598), 1.0)]))[0, 1])) for x in np.linspace(-0.590, 0.590, 24)]
    line = rounded([*lead, (fold, 1.275), (fold, HIND), (-fold, HIND), (-fold, 1.275)], [0.02, *[0.4] * 22, 0.02, 0.03, 0.07, 0.07, 0.03], 0.04)
    panel("roof", "paint", roof, grown(line, -0.001), (0, 0, 1), cell=0.03)
    ys = np.linspace(1.34, HIND - 0.03, 40)
    ditch = roof(np.column_stack([np.full(40, fold - 0.008), ys]))
    sweep("roof strip", "black rubber", ditch - (0.001, 0, 0.004), [(-0.007, -0.004), (0.007, -0.004), (0.007, 0.004), (-0.007, 0.004)], mirror=True)
    panel("ceiling", "trim light", roof, rounded([(-0.56, 1.28), (0.56, 1.28), (0.56, 2.62), (-0.56, 2.62)], 0.03), (0, 0, -1), sunk=-0.03)
    aerial(2.36, 1.822)


def cab_back():
    line = rounded([*BACK[2:], (2.436, 0.462), (2.745, 0.462), (2.775, 0.80), (2.800, 1.10), (2.815, 1.39), (2.780, CORNER - 0.004), (2.545, 1.7335)], [0.05, 0.2, *[0.4] * 6, 0.09, 0.03, 0.02, 0.02, 0.3, 0.3, 0.3, 0.02, 0.01])
    panel("cab corner", "paint", hind_corner, grown(line, -GAP), LEFT, cell=0.018, mirror=True)
    wall = lambda uv: np.stack([uv[:, 0], CAB(uv[:, 1]) + 0.0005, uv[:, 1]], 1)  # noqa: E731
    hole = rounded([(-0.690, 1.390), (0.690, 1.390), (0.578, 1.716), (-0.578, 1.716)], 0.035)
    panel("cab back", "paint", wall, rounded([(-0.80, 0.60), (0.80, 0.60), (0.760, 1.30), (0.605, 1.752), (-0.605, 1.752), (-0.760, 1.30)], 0.02), (0, 1, 0), [hole])
    window("back window", wall, hole, (0, 1, 0), clear="dark glass")
    slide = rounded([(-0.150, 1.440), (0.150, 1.440), (0.150, 1.660), (-0.150, 1.660)], 0.025)
    panel("sliding window", "black rubber", wall, slide, (0, 1, 0), [grown(slide, -0.012)], roll=0.002, deep=0.006, sunk=0.006)
    xs = np.linspace(-0.45, 0.45, 20)
    loft("roof's hind edge", "paint", wall(np.column_stack([xs, np.full(20, 1.748)])), roof(np.column_stack([xs, np.full(20, HIND)])), 0.006, (0, 1, 0.5))
    lamp = lambda uv: np.stack([uv[:, 0], 2.722 - 0.55 * (uv[:, 1] - 1.745), uv[:, 1]], 1)  # noqa: E731
    panel("third brake lamp", "white lamp", lamp, rounded([(-0.170, 1.750), (0.170, 1.750), (0.155, 1.781), (-0.155, 1.781)], 0.006), (0, 1, 0.4), roll=0.003, deep=0.02)
    panel("third brake lamp", "red lamp", lamp, rounded([(-0.060, 1.752), (0.060, 1.752), (0.070, 1.779), (-0.070, 1.779)], 0.004), (0, 1, 0.4), roll=0.002, deep=0.01, sunk=-0.002)
    # Dark behind all gaps, and what one sees of the doors from within.
    shell = rounded([(0.72, 0.53), (2.40, 0.55), (2.53, 0.70), (2.575, 1.10), (2.575, 1.55), (2.52, 1.71), (2.40, 1.734), (1.75, 1.727), (1.412, 1.700), (1.139, 1.632), (1.004, 1.566), (0.856, 1.470), (0.735, 1.350)], 0.02)
    holes = [grown(FRONT_GLASS, -0.010), grown(REAR_GLASS, -0.010)]
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.030, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.034, mirror=True)


def outside_parts():
    sill = lambda uv: side(uv) - (0.004, 0, 0)  # noqa: E731
    panel("sill", "paint", sill, rounded([(0.777, 0.452), (2.434, 0.462), (2.434, 0.5355), (1.756, 0.5235), (0.777, 0.5085)], 0.004), LEFT, cell=0.03, mirror=True)
    running_board([(0.78, 0.345), (0.945, 0.349), (0.961, 0.363), (0.963, 0.426), (0.951, 0.440), (0.78, 0.449)], 0.68, 2.565, (0.86, 2.36, 13))
    mirrors((0.968, 0.770, 1.350), 0.124, 0.084, [(0.800, 0.800, 1.300), (0.870, 0.812, 1.298), (0.900, 0.822, 1.306)], cap="paint", lamp=((1.053, 0.790, 1.318), (1.091, 0.850, 1.330)))
    mud_flap(0.490, 0.66, 0.925, 0.52, 0.298, 0.01)


def body():
    for build in (doors, windscreen, top, cab_back, outside_parts):
        build()
