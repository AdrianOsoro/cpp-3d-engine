"""Wheels: tyres with tread, and their rims."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import grown, panel, rounded, turned


def six_forks(at, side_, tyre, wide):
    """Tyre with tread, and a rim of six forked spokes."""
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
    wall = [(-half + 0.022, 0.206), (-half + 0.012, 0.222), (-half + 0.001, 0.262), (-half, 0.300), (-half + 0.004, 0.338), (-half + 0.013, 0.366)]
    outer = [(half - 0.013, 0.366), (half - 0.004, 0.338), (half - 0.003, 0.332), (half, 0.330), (half, 0.300), (half - 0.001, 0.270), (half - 0.004, 0.267), (half - 0.006, 0.240), (half - 0.012, 0.222), (half - 0.022, 0.206)]
    turned("tyre", "tyre rubber", at, out, [*wall, *[(a, shoulder(a)) for a in across], *outer], 480, wavy=tread)
    # The rim: its lip, the barrel within, and the black disc behind the spokes.
    turned("rim", "rim black", at, out, [(half - 0.030, 0.212), (half - 0.012, 0.2135), (half - 0.008, 0.210), (half - 0.010, 0.204), (half - 0.030, 0.199), (half - 0.060, 0.190), (-half + 0.05, 0.182), (-half + 0.03, 0.150)], 96)
    turned("rim lip", "rim silver", at, out, [(half - 0.0115, 0.2125), (half - 0.0072, 0.2105), (half - 0.0072, 0.2045), (half - 0.011, 0.203)], 96)
    turned("brake", "dark metal", at + out * (half - 0.13), out, [(0, 0.150), (0.024, 0.150), (0.024, 0.0)], 48)
    face_at = half - 0.026

    def disc(uv):  # the spokes lie on a shallow bowl
        r = np.linalg.norm(uv, axis=1)
        return np.asarray(at) + np.stack([side_ * (face_at - 0.022 * (1 - np.clip(r / 0.2, 0, 1)) ** 1.5 * 1.6), uv[:, 0], uv[:, 1]], 1)

    for k in range(6):
        a = k * np.pi / 3 + np.pi / 6
        turn = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
        fork = [(0.050, -0.026), (0.105, -0.030), (0.150, -0.066), (0.203, -0.074), (0.206, -0.036), (0.165, -0.032), (0.140, 0.0), (0.165, 0.032), (0.206, 0.036), (0.203, 0.074), (0.150, 0.066), (0.105, 0.030), (0.050, 0.026)]
        line = rounded(np.array(fork), [0.004, 0.02, 0.02, 0.004, 0.004, 0.012, 0.008, 0.012, 0.004, 0.004, 0.02, 0.02, 0.004], 0.02) @ turn
        panel("spoke", "rim silver", disc, line, out, roll=0.0035, deep=0.030, cell=0.03)
        panel("spoke below", "rim black", disc, grown(line, 0.005), out, roll=0.003, deep=0.030, sunk=0.006, cell=0.03)
        nut = np.asarray(at) + (side_ * (face_at - 0.030), 0.064 * np.cos(a + 0.52), 0.064 * np.sin(a + 0.52))
        turned("wheel nut", "chrome", nut, out, [(-0.01, 0.0105), (0.014, 0.0100), (0.020, 0.006), (0.020, 0.0)], 6)
    turned("hub", "rim black", at, out, [(face_at - 0.06, 0.088), (face_at - 0.034, 0.086), (face_at - 0.028, 0.080), (face_at - 0.026, 0.046), (face_at + 0.004, 0.043), (face_at + 0.010, 0.036), (face_at + 0.010, 0.0)], 48)


def hung(at, wheel):
    """A spare wheel on the back of a car, its outer side to the rear. `wheel` builds one for the car's left, about the origin."""
    before = set(bpy.data.objects)
    wheel()
    turn = Matrix.Translation([float(x) for x in at]) @ Matrix.Rotation(np.pi / 2, 4, "Z")
    for one in set(bpy.data.objects) - before:
        one.name = "spare " + one.name
        one.data.transform(turn)
