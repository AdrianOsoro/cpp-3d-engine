"""The rounder ute behind its nose: doors, windscreen, roof, the cab's back, mirrors and steps."""
import numpy as np

from cab import glass_edge, LEFT, aerial, cowl, mud_flap, panes, running_board, wipers
from cabin import window
from handles import Hollows, grip
from panels import box, grown, loft, panel, rounded, sweep
from round_skin import smooth
from s70_skin import table
from ute_8_mirror import mirrors
from ute_8_nose import DOOR
from ute_8_skin import GAP, roof, screen, side

TOP = [(0.480, 1.345), (0.526, 1.385), (0.573, 1.428), (0.667, 1.499), (0.760, 1.561), (0.854, 1.617), (0.945, 1.664), (1.045, 1.699), (1.170, 1.725), (1.345, 1.746), (1.567, 1.761)]  # the front door's upper edge
BACK = [(1.980, 1.775), (2.213, 1.779), (2.335, 1.774), (2.380, 1.761), (2.405, 1.728), (2.428, 1.688), (2.446, 1.640), (2.455, 1.591), (2.450, 1.450), (2.435, 1.340), (2.413, 1.220), (2.394, 1.110), (2.373, 0.985), (2.349, 0.850), (2.325, 0.720), (2.305, 0.650), (2.282, 0.594), (2.245, 0.566), (2.200, 0.548)]  # the rear one's upper and hind edge
BETWEEN = [(1.516, 0.545), (1.503, 0.640), (1.493, 0.740), (1.484, 0.865), (1.474, 0.990), (1.471, 1.085), (1.477, 1.178), (1.485, 1.240), (1.499, 1.303), (1.508, 1.398), (1.522, 1.494), (1.538, 1.590), (1.556, 1.687), (1.567, 1.761)]
FRONT_GLASS = rounded([(0.648, 1.434), (0.688, 1.466), (0.782, 1.532), (0.877, 1.590), (0.966, 1.634), (1.050, 1.664), (1.169, 1.690), (1.286, 1.706), (1.441, 1.7195), (1.480, 1.721), (1.381, 1.302), (0.940, 1.272), (0.764, 1.262), (0.672, 1.262)], [0.02, *[0.4] * 8, 0.022, 0.022, 0.4, 0.3, 0.03])
REAR_GLASS = rounded([(1.649, 1.731), (1.837, 1.740), (2.038, 1.743), (2.201, 1.741), (2.282, 1.736), (2.325, 1.717), (2.349, 1.687), (2.360, 1.646), (2.359, 1.606), (2.348, 1.561), (2.317, 1.503), (2.281, 1.442), (2.238, 1.385), (2.205, 1.344), (1.995, 1.338), (1.592, 1.316)], [0.022, *[0.4] * 12, 0.022, 0.5, 0.022])

HANDLES = [(1.337, 1.146), (2.223, 1.181)]  # their middles, (y, z)
GRIP = [(-0.134, 0.004, -0.004, 0.002, 0.004), (-0.130, 0.009, -0.009, 0.006, 0.008), (-0.120, 0.014, -0.015, 0.011, 0.012), (-0.100, 0.019, -0.023, 0.019, 0.012), (-0.071, 0.020, -0.030, 0.026, 0.011), (-0.045, 0.020, -0.022, 0.031, 0.009), (-0.020, 0.019, -0.012, 0.034, 0.008),
        (0.035, 0.018, -0.011, 0.034, 0.008), (0.055, 0.019, -0.014, 0.032, 0.009), (0.077, 0.019, -0.026, 0.028, 0.011), (0.105, 0.017, -0.022, 0.018, 0.012), (0.122, 0.012, -0.013, 0.010, 0.012), (0.130, 0.008, -0.008, 0.006, 0.008), (0.134, 0.004, -0.004, 0.002, 0.004)]  # see handles.py
with_hollows = Hollows(side, np.array(HANDLES) + (0.009, -0.001), (0.066, 0.045))


def doors():
    front = rounded([*DOOR, *TOP, *BETWEEN[-2::-1], (0.560, 0.529)], [0.02, 0.05, *[0.4] * 5, 0.1, 0.03, *[0.4] * 9, 0.01, *[0.4] * 12, 0.012, 0.03])
    rear = rounded([*BETWEEN, *BACK], [0.012, *[0.4] * 12, 0.01, *[0.4] * len(BACK)])
    folds = with_hollows.folds()
    for name, line, hole in (("front door", front, FRONT_GLASS), ("rear door", rear, REAR_GLASS)):
        panel(name, "paint", with_hollows, grown(line, -GAP), LEFT, [hole], cell=0.022, folds=folds, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.012)
    # The post between the windows is black.
    for line in ([(1.383, 1.306), (1.4965, 1.306), (1.5195, 1.494), (1.5585, 1.722), (1.482, 1.722)], [(1.5025, 1.308), (1.589, 1.312), (1.646, 1.731), (1.5645, 1.727), (1.5255, 1.494)]):
        panel("black post", "gloss black", side, rounded(line, 0.006), LEFT, roll=0.002, deep=0.004, sunk=-0.0012, cell=0.03, mirror=True)
    panel("rear window bar", "black rubber", side, rounded([(2.143, 1.340), (2.165, 1.341), (2.226, 1.740), (2.204, 1.741)], 0.004), LEFT, roll=0.002, sunk=0.004, mirror=True)
    corner = rounded([(0.486, 1.272), (0.497, 1.296), (0.517, 1.326), (0.550, 1.356), (0.618, 1.411), (0.642, 1.430), (0.667, 1.257), (0.563, 1.253), (0.499, 1.255)], [0.02, 0.1, 0.1, 0.1, 0.3, 0.006, 0.006, 0.1, 0.02])
    panel("mirror foot", "black plastic", side, corner, LEFT, roll=0.003, deep=0.006, sunk=-0.0015, mirror=True)
    belt = np.array([(0.56, 1.257), (0.764, 1.256), (0.940, 1.266), (1.372, 1.296), (1.585, 1.310), (1.995, 1.332), (2.205, 1.338)])
    ys = np.linspace(0.56, 2.20, 44)
    sweep("belt", "black plastic", side(np.column_stack([ys, np.interp(ys, *belt.T)])) + (0.001, 0, 0), [(-0.005, -0.004), (0.005, -0.004), (0.005, 0.004), (-0.005, 0.004)], LEFT, mirror=True)
    for y, z in HANDLES:
        grip(side, y, z, GRIP, "gloss black")


GLASS_CORNER = 0.09, 0.14  # of the windscreen, above: see glass_edge()
AT_DITCH, DITCH = 0.604, 0.007  # how far from the middle a black strip parts the roof from the rails over the doors, and half its width


def along(line, count):
    """As many places, evenly along the line."""
    far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    return np.stack([np.interp(np.linspace(0, far[-1], count), far, line[:, k]) for k in (0, 1)], 1)


def windscreen():
    panes(screen, GLASS_CORNER)
    # The posts beside it, from the wing up into the roof's edge.
    rim = roof_edge(-DITCH)
    inner = np.concatenate([screen(along(glass_edge(screen, GLASS_CORNER, AT_DITCH - DITCH) * (1, 0.994) - (0.005, 0), 22)), roof(np.maximum(rim, 0))])
    door = table([DOOR[-1], *TOP, *BACK[:3]], 0.02)
    y = np.concatenate([np.linspace(0.482, 1.055, 22), np.linspace(1.070, 2.33, 39)])
    outer = side(np.column_stack([y, door(y) + GAP]))
    turned = back_at(CORNER) - ROUND + ROUND * np.pi / 2  # the u where the cab's corner ends, and how far from the middle it is there
    wide = float(side(np.array([(2.4, CORNER)]))[0, 0]) - ROUND
    behind = np.concatenate([np.linspace(2.345, turned, 14), turned + wide - np.maximum(rim[40 + 13:, 0], 0)])
    outer = np.concatenate([outer, hind_corner(np.column_stack([behind, np.full(len(behind), CORNER)]))])
    rounds = smooth((np.arange(len(outer)) - 61) / 13)[:, None]
    joint = np.exp(-(((np.arange(len(outer)) - 20) / 7) ** 2))  # where the post has become the rail it is roundest
    loft("front post", "paint", outer, inner, 0.010 + 0.016 * joint, np.array((0.8, -0.4, 0.5)) * (1 - rounds) + np.array((0, 1, 0.5)) * rounds, calm=5)
    cowl(screen, 0.735, 0.172, 0.105, 1.268)
    wipers(screen, lower=0.030)
    box("eye behind the glass", "black plastic", (-0.075, 0.915, 1.620), (0.075, 1.050, 1.695), 0.015)


def top():
    edge = screen(glass_edge(screen, GLASS_CORNER))
    lead = [(x, float(np.interp(abs(x), edge[::-1, 0], edge[::-1, 1]))) for x in np.linspace(DITCH - AT_DITCH, AT_DITCH - DITCH, 30)]
    rim = roof_edge(DITCH)
    line = rounded([*lead, *rim[1:], *(rim[-2:0:-1] * (-1, 1))], [0.001, *[0.4] * 28, 0.001, *[0.4] * (2 * len(rim) - 3)], 0.04)
    panel("roof", "paint", roof, grown(line, -0.001), (0, 0, 1), cell=0.03)
    ys = np.linspace(0.940, 2.36, 60)
    ditch = roof(np.column_stack([np.full(60, AT_DITCH), ys]))
    sweep("roof strip", "black rubber", ditch - (0.001, 0, 0.004), [(-0.008, -0.004), (0.008, -0.004), (0.008, 0.002), (-0.008, 0.002)], mirror=True)
    panel("ceiling", "trim light", roof, rounded([(-0.55, 1.07), (0.55, 1.07), (0.60, 2.40), (-0.60, 2.40)], 0.03), (0, 0, -1), sunk=-0.03)
    aerial(2.10, 1.845)


CAB, ROUND, CORNER = 2.525, 0.035, 1.775  # where the cab ends, how round its hind corners are, and how high they reach


def back_at(z):  # upright, and bent towards the roof at the top
    return CAB - 0.045 * np.clip((z - 1.62) / 0.17, 0, 1) ** 2


def roof_edge(inset=0.0):
    """The left half of the line round the roof, from the windscreen to the middle behind: along the strip, round the corner and across. So the roof and the rails
    beside it end at the same line."""
    back, bend, half = np.linspace(0.962, 2.365, 40), np.linspace(0, np.pi / 2, 14)[1:], np.linspace(AT_DITCH - 0.090, 0, 20)
    corner = np.column_stack([AT_DITCH - 0.070 + 0.070 * np.cos(bend), 2.365 + 0.070 * np.sin(bend)])
    across = np.column_stack([half, 2.475 - 0.040 * (half / (AT_DITCH - 0.070)) ** 4])
    return np.concatenate([np.column_stack([np.full(40, AT_DITCH), back]), corner, across]) - (inset, 0)


def hind_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    ends = back_at(z) - ROUND
    turn = np.clip((u - ends) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - ends - ROUND * np.pi / 2, 0)
    at = side(np.column_stack([np.minimum(u, ends), z]))
    return np.stack([at[:, 0] - ROUND * (1 - np.cos(turn)) - beyond, np.where(turn > 0, ends + ROUND * np.sin(turn), u), z], 1)


def cab_back():
    line = rounded([*BACK[3:], (2.200, 0.450), (2.530, 0.450), (2.590, 0.60), (2.590, 1.20), (2.570, CORNER - 0.003), (2.338, 1.771)], [*[0.4] * len(BACK[3:]), 0.02, 0.04, 0.02, 0.2, 0.02, 0.01])
    panel("cab corner", "paint", hind_corner, grown(line, -GAP), LEFT, cell=0.018, mirror=True)
    wall = lambda uv: np.stack([uv[:, 0], back_at(uv[:, 1]) + 0.0005, uv[:, 1]], 1)  # noqa: E731
    hole = rounded([(-0.700, 1.365), (0.700, 1.365), (0.590, 1.715), (-0.590, 1.715)], 0.05)
    panel("cab back", "paint", wall, rounded([(-0.80, 0.60), (0.80, 0.60), (0.775, 1.30), (0.605, CORNER + 0.004), (-0.605, CORNER + 0.004), (-0.775, 1.30)], 0.02), (0, 1, 0), [hole])
    window("back window", wall, hole, (0, 1, 0), clear="dark glass")
    # Dark behind all gaps, and what one sees of the doors from within.
    shell = rounded([(0.47, 0.54), (2.18, 0.56), (2.29, 0.72), (2.40, 1.15), (2.43, 1.58), (2.38, 1.72), (2.30, 1.757), (1.56, 1.745), (1.17, 1.71), (0.94, 1.648), (0.76, 1.545), (0.46, 1.32)], 0.03)
    holes = [grown(FRONT_GLASS, -0.010), grown(REAR_GLASS, -0.010)]
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.030, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.034, mirror=True)


def sill():
    skin = lambda uv: side(uv) - (0.004, 0, 0)  # noqa: E731
    panel("sill", "paint", skin, rounded([(0.430, 0.445), (2.200, 0.445), (2.200, 0.5425), (0.545, 0.5245), (0.430, 0.5100)], 0.004), LEFT, cell=0.03, mirror=True)


def outside_parts():
    sill()
    running_board([(0.78, 0.372), (0.930, 0.376), (0.946, 0.390), (0.948, 0.418), (0.936, 0.432), (0.78, 0.442)], 0.56, 2.44, (0.72, 2.28, 14))
    mirrors()
    mud_flap(0.500, 0.66, 0.915, 0.56)
    mud_flap(3.530, 0.615, 0.915, 0.60, name="rear flap")


def body(outside=outside_parts):
    for build in (doors, windscreen, top, cab_back, outside):
        build()
