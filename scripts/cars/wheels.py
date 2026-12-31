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
    """A glossy black wheel. Six short spokes slope up from the hub, each into a bright bracket round a window; between two of them a gap goes right through.
    Measured from photographs; both halves of a bracket agreed to within a hundredth of the radius."""
    out, big = (side_, 0, 0), 0.975 * rim
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, road=True, lip=None)
    window = with_other_half([(0.646, 0.151), (0.793, 0.257), *arc(0.965, 0.265, 4)]) * big
    bracket = with_other_half([(0.614, 0.222), (0.822, 0.392), (0.897, 0.407), *arc(1.008, 0.430, 5)]) * big
    gap = with_other_half([(0.375, 0.042), (0.640, 0.098), (0.760, 0.066), *arc(0.965, 0.070, 3)]) * big
    bridge = np.array([*with_other_half(arc(1.008, 0.090, 3)), *with_other_half(arc(0.965, 0.090, 3))[::-1]]) * big

    def spokes(uv):
        """Lower towards the hub, and from a ridge along its middle each spoke falls off to both sides."""
        places, far = disc(uv), np.linalg.norm(uv, axis=1) / big
        aside = np.abs((np.arctan2(uv[:, 1], uv[:, 0]) + np.pi / 6) % (np.pi / 3) - np.pi / 6) * far
        within = np.clip((0.66 - far) / 0.10, 0, 1) * np.clip((far - 0.30) / 0.10, 0, 1)
        places[:, 0] -= side_ * (0.014 * np.clip((0.64 - far) / 0.30, 0, 1) + 0.050 * within * np.clip(aside - 0.09, 0, None))
        return places

    holes = []
    for k in range(6):
        here, between = turned_by(k * np.pi / 3), turned_by((k + 0.5) * np.pi / 3)
        opening = rounded(window, [0.008, 0.012, 0.007, *[0.0] * 6, 0.007, 0.012, 0.008], 0.02) @ here
        cut = rounded(gap, [0.005, 0.02, 0.02, 0.003, *[0.0] * 4, 0.003, 0.02, 0.02, 0.005], 0.02) @ between
        holes += [opening, cut]
        line = rounded(bracket, [0.010, 0.012, 0.006, 0.001, *[0.0] * 8, 0.001, 0.006, 0.012, 0.010], 0.02) @ here
        panel("rim bracket", "machined", disc, line, out, [grown(opening, 0.0008)], roll=0.0015, deep=0.016, sunk=-0.004, cell=0.02)
        panel("rim bridge", "machined", disc, rounded(bridge, 0.0, 0.02) @ between, out, roll=0.0015, deep=0.010, sunk=-0.004, cell=0.02)
        for hole in (opening, cut):
            panel("window's wall", "gloss black", spokes, grown(hole, 0.0012), out, [grown(hole, -0.0045)], roll=0.0015, deep=0.040, sunk=0.010, cell=0.02)
    panel("rim face", "gloss black", spokes, circle((0, 0), 0.985 * rim, 120), out, holes, roll=0.003, deep=0.045, cell=0.010)
    # The hub is a low six-cornered boss; its nuts stand at its corners, on a circle of 139.7 mm, in front of the spokes.
    low = face_at - 0.036
    turned("hub", "gloss black", at, out, [(low - 0.03, 0.060), (low + 0.004, 0.058), (low + 0.010, 0.053), (low + 0.013, 0.046), (low + 0.013, 0.0)], 60)
    for k in range(6):
        a = k * np.pi / 3
        nut = np.asarray(at) + (side_ * low, 0.0699 * np.cos(a), 0.0699 * np.sin(a))
        turned("wheel nut", "chrome", nut, out, [(-0.012, 0.0150), (0.002, 0.0145), (0.004, 0.0120), (0.012, 0.0115), (0.016, 0.0085), (0.0175, 0.0)], 6)


def machined_star(at, side_, tyre, wide, rim):
    """A dark grey wheel whose outer faces were turned bright: a star of five long spokes, a blade beside each, and the thin edge at the tyre. Between them five sunk
    spokes, left grey, run out from the nuts. All places are shares of the rim's radius, (to the right, up) as seen from outside, from a photograph taken straight at it.
    It is the same casting on both sides of a car, so it always turns one way."""
    out = (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, road=True, lip=None)
    spoke = [(0.036, 0.168), (0.054, 0.255), (0.062, 0.295), (0.078, 0.496), (0.108, 0.985), (0.150, 0.979), (0.173, 0.389), (0.117, 0.287), (0.142, 0.209), (0.118, 0.160)]
    blade = [(0.150, 0.300), (0.142, 0.212), (0.230, 0.220), (0.687, 0.712), (0.655, 0.742)]
    sunk = [(-0.140, 0.200), (-0.155, 0.335), (-0.290, 0.890), (-0.115, 0.950), (-0.060, 0.335), (0.020, 0.215)]
    fifth = [np.array(line) @ np.diag([side_, 1]) * rim for line in (spoke, blade, sunk)]
    star = []
    for k in range(5):
        turn = turned_by(2 * np.pi * k / 5)
        lines = [line @ turn for line in fifth]
        star.append(lines[0])
        edge = rounded(lines[1], 0.0015, 0.02)
        panel("rim blade", "machined", disc, edge, out, roll=0.0008, deep=0.004, sunk=-0.0015, cell=0.02)
        panel("spoke's flank", "rim graphite", disc, grown(edge, 0.0030), out, roll=0.0025, deep=0.034, sunk=0.0040, cell=0.02)
        panel("spoke's flank", "rim graphite", disc, grown(rounded(lines[0], 0.0015, 0.02), 0.0030), out, roll=0.0025, deep=0.034, sunk=0.0040, cell=0.02)
        panel("sunk spoke", "rim graphite", disc, rounded(lines[2], [0.01, 0.03, 0.01, 0.01, 0.03, 0.01], 0.012), out, roll=0.008, deep=0.030, sunk=0.017, cell=0.012)
    # In one piece, from spoke to spoke round the middle; the nuts stand in the corners between them.
    line = rounded(np.concatenate(star[::-side_]), 0.0015, 0.02)
    panel("rim star", "machined", disc, line, out, roll=0.0008, deep=0.004, sunk=-0.0015, cell=0.02)
    turned("rim edge", "machined", at, out, [(face_at - 0.004, 1.002 * rim), (face_at + 0.0010, 0.998 * rim), (face_at + 0.0015, 0.975 * rim), (face_at, 0.970 * rim)], 120)
    turned("rim slope", "rim graphite", at, out, [(face_at + 0.0004, 0.971 * rim), (face_at - 0.004, 0.955 * rim), (face_at - 0.050, 0.800 * rim), (face_at - 0.070, 0.780 * rim)], 120)
    turned("hub", "rim graphite", at, out, [(face_at - 0.075, 0.078), (face_at - 0.048, 0.077), (face_at - 0.042, 0.072), (face_at - 0.040, 0.0)], 60)
    for k in range(5):  # five on a circle of 114.3 mm
        a = np.pi / 2 + side_ * (0.230 - 2 * np.pi * k / 5)
        nut = np.asarray(at) + (side_ * (face_at - 0.042), 0.05715 * np.cos(a), 0.05715 * np.sin(a))
        turned("nut's seat", "rim graphite", nut, out, [(-0.01, 0.0185), (0.012, 0.0180), (0.014, 0.0165), (0.003, 0.0150), (0.0, 0.0)], 32)
        turned("wheel nut", "chrome", nut, out, [(0.0, 0.0118), (0.012, 0.0115), (0.020, 0.0100), (0.0225, 0.0060), (0.023, 0.0)], 6)
    level = float(abs(disc(np.array([(0.030, 0.0)]))[0, 0] - at[0]))
    turned("hub cap", "gloss black", at, out, [(level - 0.02, 0.0305), (level + 0.0045, 0.0300), (level + 0.0060, 0.0285), (level + 0.0064, 0.0)], 48)


def hung(at, wheel, lying=False):
    """A spare wheel on the back of a car, its outer side to the rear, or `lying` with that side up. `wheel` builds one for the car's left, about the origin."""
    before = set(bpy.data.objects)
    wheel()
    turn = Matrix.Translation([float(x) for x in at]) @ (Matrix.Rotation(-np.pi / 2, 4, "Y") if lying else Matrix.Rotation(np.pi / 2, 4, "Z"))
    for one in set(bpy.data.objects) - before:
        one.name = "spare " + one.name
        one.data.transform(turn)
