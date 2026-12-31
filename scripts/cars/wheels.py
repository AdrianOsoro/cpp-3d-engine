"""Wheels: tyres with tread, and their rims."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import circle, grown, panel, rounded, turned


FORK = [(0.050, -0.026), (0.105, -0.030), (0.150, -0.066), (0.203, -0.074), (0.206, -0.036), (0.165, -0.032), (0.140, 0.0)]  # half of a spoke, (outwards, aside)
RIM = 0.2135  # what all measures here are for: a rim of 16 inches


def tyre_on_rim(at, side_, tyre, wide, rim):
    """Tyre with tread, its rim without spokes, the brake. Gives the shallow bowl on which the spokes lie, a surface for panel(), and how far out that is."""
    grows = rim / RIM

    def wall_at(radius):  # a larger rim leaves less of the tyre's wall
        return rim + (radius - RIM) * (tyre - rim) / (0.389 - RIM)

    out = np.array([side_, 0, 0])
    half = wide / 2
    grooves = (-0.052, 0.0, 0.052)

    def tread(t, along, radius):
        if radius < tyre - 0.012:
            return np.full(len(t), radius)
        if any(abs(along - g) < 0.006 for g in grooves):
            return np.full(len(t), tyre - 0.010)
        row = int(np.floor((along + half) / 0.052))
        phase = (t / (2 * np.pi) * 60 + 0.37 * row + along * 6) % 1
        return np.where(phase < 0.16, radius - 0.008, radius)

    across = [-0.112, -0.105, -0.085, -0.0601, -0.060, -0.0579, -0.057, -0.047, -0.0461, -0.040, -0.020, -0.0061, -0.005, 0.005, 0.0061, 0.020, 0.040, 0.0461, 0.047, 0.057, 0.0579, 0.060, 0.085, 0.105, 0.112]
    shoulder = lambda a: tyre - 0.0045 * (abs(a) / half) ** 2 - 0.010 * max(0, (abs(a) - 0.098) / 0.016) ** 2  # noqa: E731
    wall = [(-half + 0.022, wall_at(0.206)), (-half + 0.012, wall_at(0.222)), (-half + 0.001, wall_at(0.262)), (-half, wall_at(0.300)), (-half + 0.004, wall_at(0.338)), (-half + 0.013, wall_at(0.366))]
    outer = [(half - 0.013, wall_at(0.366)), (half - 0.004, wall_at(0.338)), (half - 0.003, wall_at(0.332)), (half, wall_at(0.330)), (half, wall_at(0.300)), (half - 0.001, wall_at(0.270)), (half - 0.004, wall_at(0.267)), (half - 0.006, wall_at(0.240)), (half - 0.012, wall_at(0.222)), (half - 0.022, wall_at(0.206))]
    turned("tyre", "tyre rubber", at, out, [*wall, *[(a, shoulder(a)) for a in across], *outer], 480, wavy=tread)
    # The rim: its lip, the barrel within, and the black disc behind the spokes.
    turned("rim", "rim black", at, out, [(half - 0.030, 0.212 * grows), (half - 0.012, 0.2135 * grows), (half - 0.008, 0.210 * grows), (half - 0.010, 0.204 * grows), (half - 0.030, 0.199 * grows), (half - 0.060, 0.190 * grows), (-half + 0.05, 0.182 * grows), (-half + 0.03, 0.150 * grows)], 96)
    turned("rim lip", "rim silver", at, out, [(half - 0.0115, 0.2125 * grows), (half - 0.0072, 0.2105 * grows), (half - 0.0072, 0.2045 * grows), (half - 0.011, 0.203 * grows)], 96)
    turned("brake", "dark metal", at + out * (half - 0.13), out, [(0, 0.150 * grows), (0.024, 0.150 * grows), (0.024, 0.0 * grows)], 48)
    face_at = half - 0.026

    def disc(uv):  # the spokes lie on a shallow bowl
        r = np.linalg.norm(uv, axis=1)
        return np.asarray(at) + np.stack([side_ * (face_at - 0.022 * (1 - np.clip(r / (0.2 * grows), 0, 1)) ** 1.5 * 1.6), uv[:, 0], uv[:, 1]], 1)

    return disc, face_at


def nuts_and_hub(at, side_, face_at, nuts=6, cap=0.043, stuff="rim black"):
    out = np.array([side_, 0, 0])
    way = 0.064 if nuts == 6 else 0.052  # from the middle to a nut
    for k in range(nuts):
        a = k * 2 * np.pi / nuts + np.pi / 6 + 0.52
        nut = np.asarray(at) + (side_ * (face_at - 0.030), way * np.cos(a), way * np.sin(a))
        turned("wheel nut", "chrome", nut, out, [(-0.01, 0.0105), (0.014, 0.0100), (0.020, 0.006), (0.020, 0.0)], 6)
    wide = cap / 0.043
    turned("hub", stuff, at, out, [(face_at - 0.06, 0.088 * wide), (face_at - 0.034, 0.086 * wide), (face_at - 0.028, 0.080 * wide), (face_at - 0.026, 0.046 * wide), (face_at + 0.004, cap), (face_at + 0.010, 0.036 * wide), (face_at + 0.010, 0.0)], 48)


def six_forks(at, side_, tyre, wide, rim=RIM):
    """A wheel of six bright forked spokes. `rim`: its radius."""
    grows, out = rim / RIM, (side_, 0, 0)
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim)
    for k in range(6):
        a = k * np.pi / 3 + np.pi / 6
        turn = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
        line = rounded(np.array([*FORK, *[(r, -a) for r, a in FORK[-2::-1]]]) * grows, [0.004, 0.02, 0.02, 0.004, 0.004, 0.012, 0.008, 0.012, 0.004, 0.004, 0.02, 0.02, 0.004], 0.02) @ turn
        panel("spoke", "rim silver", disc, line, out, roll=0.0035, deep=0.030, cell=0.03)
        panel("spoke below", "rim black", disc, grown(line, 0.005), out, roll=0.003, deep=0.030, sunk=0.006, cell=0.03)
    nuts_and_hub(at, side_, face_at)


def six_windows(at, side_, tyre, wide, rim):
    """A black wheel with six windows, a bright bracket round the outer side of each."""
    out, big = (side_, 0, 0), rim / 0.2385
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim)
    half = [(0.2235, 0.030), (0.2130, 0.066), (0.1930, 0.0850), (0.1230, 0.0555)]  # of a bracket, (outwards, aside)
    within = [(0.1280, 0.0370), (0.1790, 0.0600), (0.1920, 0.0510), (0.2030, 0.0240)]
    window = [(0.1130, 0.0230), *within]
    whole = lambda line: np.array([*line, *[(r, -a) for r, a in line[::-1]]]) * big  # noqa: E731
    holes = []
    for k in range(6):
        a = k * np.pi / 3
        turn = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
        holes.append(rounded(whole(window), [0.012, 0.03, 0.015, 0.02, 0.03, 0.03, 0.02, 0.015, 0.03, 0.012], 0.02) @ turn)
        bracket = [*half, *within, *[(r, -a) for r, a in within[::-1]], *[(r, -a) for r, a in half[::-1]]]
        line = rounded(np.array(bracket) * big, [0.05, 0.03, 0.015, 0.005, 0.005, 0.015, 0.02, 0.03, 0.03, 0.02, 0.015, 0.005, 0.005, 0.015, 0.03, 0.05], 0.02) @ turn
        panel("rim bracket", "rim silver", disc, line, out, roll=0.0025, deep=0.012, sunk=-0.003, cell=0.03)
    panel("rim face", "rim black", disc, circle((0, 0), 0.9 * rim + 0.012, 96), out, holes, roll=0.005, deep=0.035, cell=0.02)
    nuts_and_hub(at, side_, face_at)


def ten_blades(at, side_, tyre, wide, rim):
    """A bright wheel of ten blades, two and two a little closer together, each hollowed along one side."""
    out, big = (side_, 0, 0), rim / 0.2415
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim)
    blade = np.array([(0.040, -0.018), (0.110, -0.0175), (0.180, -0.0240), (0.2290, -0.0350), (0.2315, -0.0060), (0.2290, 0.0190), (0.180, 0.0165), (0.110, 0.0145), (0.040, 0.016)]) * big
    for k in range(10):
        s = 1 if k % 2 else -1
        a = 2 * np.pi * (k // 2) / 5 + s * 0.285
        turn = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
        line = rounded(blade * (1, s), [0.004, 0.1, 0.1, 0.004, 0.03, 0.004, 0.1, 0.1, 0.004], 0.02) @ turn
        panel("blade", "rim silver", disc, line, out, roll=0.004, deep=0.034, cell=0.03)
        groove = rounded(np.array([(0.100, -0.0135), (0.150, -0.0170), (0.215, -0.0285), (0.213, -0.0190), (0.150, -0.0095)]) * big * (1, s), [0.003, 0.1, 0.004, 0.006, 0.1], 0.02) @ turn
        panel("blade's hollow", "satin", disc, groove, out, roll=0.001, deep=0.002, sunk=-0.0007, cell=0.03)
    holes = [circle((0.052 * np.cos(a), 0.052 * np.sin(a)), 0.0098, 20) for a in 2 * np.pi * np.arange(5) / 5 + np.pi / 6 + 0.52]
    panel("hub face", "rim silver", disc, circle((0, 0), 0.071 * big, 48), out, holes, roll=0.004, deep=0.03, sunk=-0.0015, cell=0.012)
    nuts_and_hub(at, side_, face_at - 0.012, 5, 0.029, "satin")


def hung(at, wheel):
    """A spare wheel on the back of a car, its outer side to the rear. `wheel` builds one for the car's left, about the origin."""
    before = set(bpy.data.objects)
    wheel()
    turn = Matrix.Translation([float(x) for x in at]) @ Matrix.Rotation(np.pi / 2, 4, "Z")
    for one in set(bpy.data.objects) - before:
        one.name = "spare " + one.name
        one.data.transform(turn)
