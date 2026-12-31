"""Wheels: tyres with tread, and their rims."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import circle, grown, loft, panel, rounded, turned
from tyres import all_terrain, tyre as tyre_with_blocks

RIM = 0.2135  # what all measures here are for: a rim of 16 inches


def plain_tyre(at, side_, tyre, wide, rim, road):
    def wall_at(radius):  # a larger rim leaves less of the tyre's wall
        return rim + (radius - RIM) * (tyre - rim) / (0.389 - RIM)

    half = wide / 2
    grooves = (-0.052, 0.0, 0.052)
    blocks, deep, gap = (72, 0.003, 0.10) if road else (60, 0.008, 0.16)

    def tread(t, along, radius):
        if radius < tyre - 0.012:
            return np.full(len(t), radius)
        if any(abs(along - g) < 0.006 for g in grooves):
            return np.full(len(t), tyre - 0.010)
        row = int(np.floor((along + half) / 0.052))
        phase = (t / (2 * np.pi) * blocks + 0.37 * row + along * 6) % 1
        return np.where(phase < gap, radius - deep, radius)

    across = [-0.112, -0.105, -0.085, -0.0601, -0.060, -0.0579, -0.057, -0.047, -0.0461, -0.040, -0.020, -0.0061, -0.005, 0.005, 0.0061, 0.020, 0.040, 0.0461, 0.047, 0.057, 0.0579, 0.060, 0.085, 0.105, 0.112]
    shoulder = lambda a: tyre - 0.0045 * (abs(a) / half) ** 2 - 0.010 * max(0, (abs(a) - 0.098) / 0.016) ** 2  # noqa: E731
    wall = [(-half + 0.022, wall_at(0.206)), (-half + 0.012, wall_at(0.222)), (-half + 0.001, wall_at(0.262)), (-half, wall_at(0.300)), (-half + 0.004, wall_at(0.338)), (-half + 0.013, wall_at(0.366))]
    outer = [(half - 0.013, wall_at(0.366)), (half - 0.004, wall_at(0.338)), (half - 0.003, wall_at(0.332)), (half, wall_at(0.330)), (half, wall_at(0.300)), (half - 0.001, wall_at(0.270)), (half - 0.004, wall_at(0.267)), (half - 0.006, wall_at(0.240)), (half - 0.012, wall_at(0.222)), (half - 0.022, wall_at(0.206))]
    turned("tyre", "tyre rubber", at, (side_, 0, 0), [*wall, *[(a, shoulder(a)) for a in across], *outer], 480, wavy=tread)


def tyre_on_rim(at, side_, tyre, wide, rim, road=False, lip="rim silver", design=None):
    """Tyre with tread, its rim without spokes, the brake. `design`: its tread, from tyres.py. `road`: straight ribs in place of blocks. `lip`: what the ring before the spokes is of;
    without one the wheel's face itself reaches the tyre. Gives the shallow bowl on which the spokes lie, a surface for panel(), and how far out that is."""
    grows = rim / RIM

    out = np.array([side_, 0, 0])
    half = wide / 2
    if design:
        tyre_with_blocks(at, side_, tyre, wide, rim, design)
    else:
        plain_tyre(at, side_, tyre, wide, rim, road)
    edge = [(half - 0.008, 0.210 * grows), (half - 0.010, 0.204 * grows)] if lip else [(half - 0.008, 0.2125 * grows), (half - 0.013, 0.2108 * grows)]
    # The rim: its lip, the barrel within, and the black disc behind the spokes.
    turned("rim", "rim black", at, out, [(half - 0.030, 0.212 * grows), (half - 0.012, 0.2135 * grows), *edge, (half - 0.030, 0.199 * grows), (half - 0.060, 0.190 * grows), (-half + 0.05, 0.182 * grows), (-half + 0.03, 0.150 * grows)], 96)
    if lip:
        turned("rim lip", lip, at, out, [(half - 0.0115, 0.2125 * grows), (half - 0.0072, 0.2105 * grows), (half - 0.0072, 0.2045 * grows), (half - 0.011, 0.203 * grows)], 96)
    turned("brake", "dark metal", at + out * (half - 0.13), out, [(0, 0.150 * grows), (0.024, 0.150 * grows), (0.024, 0.0 * grows)], 48)
    face_at = half - (0.026 if lip else 0.015)

    def disc(uv):  # the spokes lie on a shallow bowl
        r = np.linalg.norm(uv, axis=1)
        return np.asarray(at) + np.stack([side_ * (face_at - 0.022 * (1 - np.clip(r / (0.2 * grows), 0, 1)) ** 1.5 * 1.6), uv[:, 0], uv[:, 1]], 1)

    return disc, face_at


def nuts_and_hub(at, side_, face_at, nuts=6, cap=0.043, stuff="rim black", way=None, first=np.pi / 6 + 0.52):
    """`way`: from the middle to a nut; `first`: the angle of one of them."""
    out = np.array([side_, 0, 0])
    way = way or (0.064 if nuts == 6 else 0.052)
    for k in range(nuts):
        a = k * 2 * np.pi / nuts + first
        nut = np.asarray(at) + (side_ * (face_at - 0.030), way * np.cos(a), way * np.sin(a))
        turned("wheel nut", "chrome", nut, out, [(-0.01, 0.0128), (0.014, 0.0122), (0.021, 0.007), (0.021, 0.0)], 6)
    wide = cap / 0.043
    base = min(wide, 1)
    turned("hub", stuff, at, out, [(face_at - 0.06, 0.088 * base), (face_at - 0.034, 0.086 * base), (face_at - 0.028, 0.080 * base), (face_at - 0.026, 0.046 * wide), (face_at + 0.004, cap), (face_at + 0.010, 0.036 * wide), (face_at + 0.010, 0.0)], 48)


def turned_by(a):
    return np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])


def with_other_half(line):  # (outwards, aside), from the hub to the rim
    return np.array([*line, *[(r, -a) for r, a in line[::-1]]])


def arc(radius, half, count=9):  # half of an arc about the axis, from its end to its middle, for with_other_half()
    return [(radius * np.cos(a), radius * np.sin(a)) for a in np.linspace(half, half / count, count)]


def arc_both(radius, half, count=13):  # all of an arc about the axis
    return [(radius * np.cos(a), radius * np.sin(a)) for a in np.linspace(half, -half, count)]


def six_broad_spokes(at, side_, tyre, wide, rim):
    """Six broad flat spokes, all of it painted silver. Round each window between two of them runs a bright edge, which steps on to the spoke before it meets the rim.
    Its measures are shares of the rim's radius, from a photograph straightened so that all six windows came out alike."""
    out = (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, lip=None)
    window = with_other_half([(0.352, 0.045), *arc(0.952, 0.305, 4)]) * rim
    edge = with_other_half([(0.262, 0.078), (0.730, 0.295), (0.767, 0.351), (0.843, 0.398), *arc(0.982, 0.425, 5)]) * rim
    corners = [0.006, 0.010, *[0.0] * 6, 0.010, 0.006]
    steps = [0.008, 0.004, 0.008, 0.012, 0.008, *[0.0] * 8, 0.008, 0.012, 0.008, 0.004, 0.008]
    holes = []
    for k in range(6):
        turn = turned_by(k * np.pi / 3 + np.pi / 6)
        holes.append(rounded(window, corners, 0.02) @ turn)
        panel("window's edge", "rim silver", disc, rounded(edge, steps, 0.02) @ turn, out, [grown(holes[-1], 0.0012)], roll=0.0024, deep=0.020, sunk=-0.0085, cell=0.02)
        foot = np.array([*(rounded(edge, steps, 0.01) @ turn), rounded(edge, steps, 0.01)[0] @ turn])
        away = grown(foot[:-1], 0.0045)
        if len(away) == len(foot) - 1:  # the frame's outer wall slopes down on to the spokes
            loft("window's edge", "rim silver", disc(foot) + np.array(out) * 0.0068, disc(np.array([*away, away[0]])) - np.array(out) * 0.0004, 0, out, mirror=False)
        # The windows' walls run in slanted, and past the outer one shows the barrel.
        deep = lambda line, far: disc(np.array(line) * rim @ turn) - np.array(out) * far  # noqa: E731, B023
        loft("window wall", "rim silver", deep(arc_both(0.955, 0.310), -0.004), deep(arc_both(0.850, 0.265), 0.040), 0, (side_, *(np.array((-0.5, 0)) @ turn)), mirror=False)
        for s in (1, -1):
            loft("window wall", "rim silver", deep([(0.350, s * 0.047), (0.910, s * 0.290)], -0.004), deep([(0.420, s * 0.036), (0.850, s * 0.222)], 0.034), 0, (side_, *(np.array((0, -0.5 * s)) @ turn)), mirror=False)
        loft("window wall", "rim silver", deep([(0.350, 0.047), (0.350, -0.047)], -0.004), deep([(0.420, 0.036), (0.420, -0.036)], 0.034), 0, (side_, *(np.array((0.5, 0)) @ turn)), mirror=False)
    panel("rim face", "rim silver", disc, circle((0, 0), 0.985 * rim, 120), out, holes, roll=0.003, deep=0.040, cell=0.02)
    # A flat hub, sunk to the spokes; its six nuts, on a circle of 139.7 mm, each stand in a dark hollow.
    level = face_at - 0.0165
    turned("hub", "rim silver", at, out, [(level - 0.030, 0.0765), (level - 0.002, 0.0760), (level, 0.0740), (level, 0.0335), (level - 0.003, 0.0330)], 72)
    turned("hub cap ring", "chrome", at, out, [(level - 0.003, 0.0338), (level + 0.0022, 0.0334), (level + 0.0028, 0.0322), (level + 0.0022, 0.0312)], 64)
    turned("hub cap", "badge blue", at, out, [(level, 0.0318), (level + 0.0020, 0.0314), (level + 0.0030, 0.0290), (level + 0.0036, 0.0)], 64)
    for k in range(6):
        a = k * np.pi / 3
        nut = np.asarray(at) + (side_ * level, 0.0699 * np.cos(a), 0.0699 * np.sin(a))
        turned("nut hollow", "dark metal", nut, out, [(-0.001, 0.0163), (0.0006, 0.0160), (0.0004, 0.0145), (0.0001, 0.0)], 32)
        turned("wheel nut", "chrome", nut, out, [(-0.001, 0.0142), (0.003, 0.0138), (0.0042, 0.0120)], 32)
        turned("wheel nut", "chrome", nut, out, [(0.003, 0.0118), (0.016, 0.0112), (0.021, 0.0070), (0.0225, 0.0)], 6)


def five_brackets(at, side_, tyre, wide, rim=RIM):
    """A black wheel with five sunk spokes, a bright leg along each side of them. The legs of neighbours meet at the hub, with a window and a bright dash between
    them. Measured like the one above; it is dished, so where its nuts are was worked out from two photographs taken from different sides."""
    out = (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, lip=None)
    window = with_other_half([(0.580, 0.066), (0.800, 0.200), *arc(0.905, 0.280, 3)]) * rim
    channel = with_other_half([(0.440, 0.120), (0.750, 0.142), *arc(0.945, 0.128, 3)]) * rim
    leg = np.array([(0.434, 0.150), (0.690, 0.328), (0.823, 0.450), (0.862, 0.489), *[(0.980 * np.cos(a), 0.980 * np.sin(a)) for a in np.linspace(0.500, 0.355, 6)], (0.802, 0.224), (0.545, 0.075)])
    leg = np.concatenate([leg, leg[::-1] * (1, -1)]) * rim  # from one spoke across the hub to the next
    dash = np.array([*[(0.978 * np.cos(a), 0.978 * np.sin(a)) for a in np.linspace(-0.175, 0.175, 9)], *[(0.925 * np.cos(a), 0.925 * np.sin(a)) for a in np.linspace(0.160, -0.160, 9)]]) * rim
    bridge = np.array([*[(0.980 * np.cos(a), 0.980 * np.sin(a)) for a in np.linspace(-0.130, 0.130, 9)], *[(0.957 * np.cos(a), 0.957 * np.sin(a)) for a in np.linspace(0.130, -0.130, 9)]]) * rim
    radii = [0.006, 0.02, 0.006, 0.001, *[0.0] * 5, 0.004, 0.008, 0.006]
    holes = []
    for k in range(5):
        between, gap = turned_by(2 * np.pi * k / 5 + np.pi / 2), turned_by(2 * np.pi * (k + 0.5) / 5 + np.pi / 2)
        sunk = rounded(channel, [0.012, 0.02, 0.007, *[0.0] * 4, 0.007, 0.02, 0.012], 0.02) @ gap
        holes += [sunk, rounded(window, [0.006, 0.02, 0.007, *[0.0] * 4, 0.007, 0.02, 0.006], 0.02) @ between]
        panel("sunk spoke", "rim black", disc, grown(sunk, 0.004), out, roll=0.001, deep=0.020, sunk=0.017, cell=0.02)
        panel("rim bracket", "rim silver", disc, rounded(leg, [*radii, *radii[::-1]], 0.02) @ between, out, roll=0.0025, deep=0.014, sunk=-0.004, cell=0.02)
        panel("rim dash", "rim silver", disc, rounded(dash, 0.0) @ between, out, roll=0.002, deep=0.010, sunk=-0.003, cell=0.02)
        panel("rim bridge", "rim silver", disc, rounded(bridge, 0.0) @ gap, out, roll=0.0015, deep=0.010, sunk=-0.004, cell=0.02)
    panel("rim face", "rim black", disc, circle((0, 0), 0.985 * rim, 120), out, holes, roll=0.003, deep=0.045, cell=0.02)
    nuts_and_hub(at, side_, face_at, 5, 0.056, way=0.075, first=np.pi / 2)  # five on a circle of 150 mm


def five_windows(at, side_, tyre, wide, rim=RIM, nuts=range(5)):
    """A dark grey wheel with five deep windows, and on each broad spoke between them a sunk wedge that runs into its nut. Traced from a photograph taken
    straight at a spare wheel. It comes without a hub; what it gives is how far out its face is. `nuts`: which of its five are there; a spare wheel hangs on three."""
    out = (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, lip=None, design=all_terrain)
    window = with_other_half([(0.445, 0.0), (0.480, 0.106), (0.577, 0.203), (0.718, 0.325), (0.828, 0.352), (0.900, 0.325), (0.926, 0.190)][1:]) * rim
    wedge = with_other_half([(0.330, 0.092), (0.640, 0.038)]) * rim
    holes = []
    for k in range(5):
        between, spoke = turned_by(2 * np.pi * k / 5 + np.pi / 2), turned_by(2 * np.pi * (k + 0.5) / 5 + np.pi / 2)
        hole = rounded(window, [0.016, 0.03, 0.03, 0.014, 0.014, 0.05, 0.05, 0.014, 0.014, 0.03, 0.03, 0.016], 0.012) @ between
        dent = rounded(wedge, [0.006, 0.004, 0.004, 0.006], 0.012) @ spoke
        holes += [hole, dent]
        panel("sunk wedge", "rim graphite", disc, grown(dent, 0.002), out, roll=0.001, deep=0.004, sunk=0.0045, cell=0.02)
        panel("window's wall", "rim graphite", disc, grown(hole, -0.0005), out, [grown(hole, -0.007)], roll=0.0015, deep=0.040, sunk=0.012, cell=0.02)
    middle = circle((0, 0), 0.052, 48)
    panel("rim face", "rim graphite", disc, circle((0, 0), 0.985 * rim, 120), out, [*holes, middle], roll=0.003, deep=0.030, cell=0.016)
    for k in range(5):  # five nuts on a circle of 150 mm
        a = 2 * np.pi * (k + 0.5) / 5 + np.pi / 2
        place = np.asarray(at) + (side_ * (face_at - 0.034), 0.075 * np.cos(a), 0.075 * np.sin(a))
        turned("nut's seat", "alloy", place, out, [(-0.01, 0.0215), (0.0065, 0.0215), (0.008, 0.0200), (0.003, 0.0135), (-0.006, 0.0125)], 32)
        if k in nuts:
            turned("wheel nut", "chrome", place, out, [(-0.01, 0.0145), (0.004, 0.0145), (0.005, 0.0125), (0.018, 0.0120), (0.024, 0.0085), (0.026, 0.0)], 6)
        else:
            turned("nut hole", "dark", place, out, [(-0.006, 0.0130), (-0.005, 0.0)], 24)
    turned("collar", "rim graphite", at, out, [(face_at - 0.045, 0.0615), (face_at - 0.027, 0.0605), (face_at - 0.0245, 0.0575), (face_at - 0.0265, 0.0545), (face_at - 0.045, 0.0530)], 64)
    return face_at


def six_brackets(at, side_, tyre, wide, rim):
    """A black wheel with six windows, each in a bright bracket that is broad at the rim and thin towards the hub, and sunk spokes between them. Measured from a
    photograph; both halves of a bracket agreed to within a hundredth of the radius."""
    out, big = (side_, 0, 0), 0.975 * rim
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, lip=None)
    window = with_other_half([(0.646, 0.151), (0.793, 0.257), *arc(0.980, 0.265, 4)]) * big
    bracket = with_other_half([(0.614, 0.222), (0.822, 0.392), (0.897, 0.407), *arc(1.008, 0.430, 5)]) * big
    channel = with_other_half([(0.560, 0.105), (0.643, 0.106), (0.905, 0.058), *arc(0.965, 0.075, 3)]) * big
    bridge = np.array([*with_other_half(arc(1.008, 0.090, 3)), *with_other_half(arc(0.980, 0.090, 3))[::-1]]) * big
    holes = []
    for k in range(6):
        here, between = turned_by(k * np.pi / 3), turned_by((k + 0.5) * np.pi / 3)
        opening = rounded(window, [0.008, 0.012, 0.007, *[0.0] * 6, 0.007, 0.012, 0.008], 0.02) @ here
        sunk = rounded(channel, [0.006, 0.02, 0.01, 0.003, *[0.0] * 4, 0.003, 0.01, 0.02, 0.006], 0.02) @ between
        holes += [opening, sunk]
        panel("sunk spoke", "rim black", disc, grown(sunk, 0.004), out, roll=0.001, deep=0.020, sunk=0.017, cell=0.02)
        line = rounded(bracket, [0.010, 0.012, 0.006, 0.001, *[0.0] * 8, 0.001, 0.006, 0.012, 0.010], 0.02) @ here
        panel("rim bracket", "rim silver", disc, line, out, [grown(opening, 0.0008)], roll=0.002, deep=0.016, sunk=-0.004, cell=0.02)
        panel("rim bridge", "rim silver", disc, rounded(bridge, 0.0, 0.02) @ between, out, roll=0.0015, deep=0.010, sunk=-0.004, cell=0.02)
    panel("rim face", "rim black", disc, circle((0, 0), 0.985 * rim, 120), out, holes, roll=0.003, deep=0.045, cell=0.02)
    nuts_and_hub(at, side_, face_at, 6, 0.046, way=0.0699, first=0)


def ten_blades(at, side_, tyre, wide, rim):
    """A bright wheel of ten blades in pairs, thin at the hub and broad at the rim. From a ridge along one side a blade falls steeply to the opening, and from a
    fold in its middle gently to the other. Measured from a photograph. It is the same casting on both sides of a car, so seen from outside it always turns one way."""
    out = (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, road=True, lip=None)
    broad = [(0.150, 0.135), (0.420, 0.242), (0.650, 0.252), (0.860, 0.286), (0.930, 0.288), (0.970, -0.094), (0.905, -0.066), (0.620, 0.036), (0.320, 0.080), (0.150, 0.104)]
    slim = [(0.180, -0.085), (0.430, -0.080), (0.550, -0.130), (0.800, -0.236), (0.942, -0.255), (0.800, -0.555), (0.740, -0.500), (0.560, -0.360), (0.300, -0.205), (0.170, -0.115)]
    ridges = [((0.150, 0.118), (0.880, 0.232), -0.75), ((0.150, 0.118), (0.960, 0.024), 0.28)], [((0.180, -0.098), (0.900, -0.400), -0.75)]  # from, to, how steeply it falls beyond

    def folded(lines, turn):
        def skin(uv):
            places, flat = disc(uv), np.asarray(uv) @ turn.T
            for start, end, steep in lines:
                way = np.subtract(end, start) / np.linalg.norm(np.subtract(end, start))
                beyond = (flat - np.array(start) * rim) @ (way[1], -way[0]) * np.sign(steep)
                places[:, 0] -= side_ * abs(steep) * np.clip(beyond, 0, None)
            return places

        return skin

    for k in range(5):
        turn = turned_by(2 * np.pi * k / 5) @ np.diag([side_, 1])
        for line, lines in zip((broad, slim), ridges):
            shape = rounded(np.array(line) * rim, [0.003, 0.03, 0.1, 0.02, 0.003, 0.003, 0.1, 0.1, 0.1, 0.003], 0.02) @ turn
            panel("blade", "rim silver", folded(lines, turn), shape, out, roll=0.002, deep=0.034, sunk=-0.001, cell=0.008, folds=[np.array(ends) * rim @ turn for *ends, _ in lines])
    panel("rim ring", "rim silver", disc, circle((0, 0), 0.985 * rim, 120), out, [circle((0, 0), 0.915 * rim, 120)], roll=0.003, deep=0.030, cell=0.03)
    first = np.pi / 2 - side_ * (np.pi / 2 - 0.06)
    pockets = [circle((0.05715 * np.cos(a), 0.05715 * np.sin(a)), 0.0155, 24) for a in 2 * np.pi * np.arange(5) / 5 + first]
    panel("hub face", "rim silver", disc, circle((0, 0), 0.400 * rim, 60), out, pockets, roll=0.006, deep=0.03, sunk=0.011, cell=0.012)
    nuts_and_hub(at, side_, face_at - 0.010, 5, 0.033, "rim silver", way=0.05715, first=first)  # five on a circle of 114.3 mm
    turned("hub cap", "gloss black", at, out, [(face_at - 0.002, 0.0270), (face_at + 0.0015, 0.0262), (face_at + 0.0020, 0.0)], 40)


def hung(at, wheel):
    """A spare wheel on the back of a car, its outer side to the rear. `wheel` builds one for the car's left, about the origin."""
    before = set(bpy.data.objects)
    wheel()
    turn = Matrix.Translation([float(x) for x in at]) @ Matrix.Rotation(np.pi / 2, 4, "Z")
    for one in set(bpy.data.objects) - before:
        one.name = "spare " + one.name
        one.data.transform(turn)
