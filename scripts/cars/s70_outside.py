"""What is fixed to the outside of the cars of the 70 series as they are sold in Australia: the snorkel, steps of bare aluminium, mirrors, and the dark wheels.
Its measures are from photographs of an Australian wagon and ute."""
import numpy as np

from panels import box, keep, outside, panel, ring, rounded, sweep, turned
from s70_body import FRONT_TRACK, REAR_TRACK, TYRE, WIDE
from wheels import five_windows

RIGHT, UP = (-1, 0, 0), (0, 0, 1)


def wheels(axles):
    for y, track, rear in ((0.0, FRONT_TRACK, False), (axles, REAR_TRACK, True)):
        for side in (1, -1):
            at = np.array([side * track / 2, y, TYRE])
            face_at = five_windows(at, side, TYRE, WIDE)
            out = (side, 0, 0)
            if rear:  # a bright cap; in front the free-wheel hub stands out much further
                turned("hub cap", "rim silver", at, out, [(face_at - 0.06, 0.048), (face_at + 0.006, 0.047), (face_at + 0.016, 0.043), (face_at + 0.021, 0.036), (face_at + 0.022, 0.0)], 48)
            else:
                turned("hub", "rim black", at, out, [(face_at - 0.06, 0.052), (face_at + 0.022, 0.050), (face_at + 0.028, 0.047), (face_at + 0.028, 0.041), (face_at + 0.031, 0.040), (face_at + 0.031, 0.0)], 48)
                turned("hub dial", "gloss black", at, out, [(face_at + 0.029, 0.026), (face_at + 0.035, 0.025), (face_at + 0.035, 0.010), (face_at + 0.032, 0.009), (face_at + 0.032, 0.0)], 32)


def steps(end):
    """Below the doors, from behind the front wheel to `end`."""
    start, high, tall, inner, outer = 0.665, 0.520, 0.052, 0.735, 0.905
    box("step", "alloy", (inner, start, high - tall), (outer, end, high), 0.006, True)
    for k in range(6):  # ribs along it
        x = inner + 0.030 + 0.024 * k
        box("step rib", "alloy", (x - 0.005, start + 0.004, high - 0.001), (x + 0.005, end - 0.004, high + 0.003), 0.0012, True)
    for a, b in ((start - 0.060, start + 0.004), (end - 0.004, end + 0.050)):
        box("step end", "black plastic", (inner - 0.004, a, high - tall - 0.004), (outer + 0.003, b, high + 0.005), 0.009, True)
    for y in np.linspace(start + 0.15, end - 0.15, 3):
        box("step bracket", "dark metal", (0.50, y - 0.030, high - tall - 0.035), (outer - 0.05, y + 0.030, high - tall), 0.004, True)


def snorkel():
    """An air box along the right of the bonnet, and from it a pipe up the windscreen's post."""
    flat = lambda x: lambda yz: np.column_stack([np.full(len(yz), x), yz])  # noqa: E731
    line = rounded([(0.748, 1.236), (0.665, 1.082), (0.610, 1.052), (-0.180, 1.066), (-0.222, 1.086), (-0.215, 1.110), (-0.155, 1.180), (-0.105, 1.200), (0.540, 1.236)], [0.012, 0.05, 0.05, 0.02, 0.01, 0.01, 0.03, 0.05, 0.03])
    panel("snorkel box", "black plastic", flat(-0.902), line, RIGHT, roll=0.018, deep=0.13, cell=0.03)
    nose = rounded([(-0.222, 1.090), (-0.060, 1.085), (-0.075, 1.120), (-0.125, 1.186), (-0.155, 1.180), (-0.215, 1.110)], 0.006)
    panel("snorkel nose", "black plastic", flat(-0.905), nose, RIGHT, roll=0.003, deep=0.02, cell=0.02)
    foot = rounded([(0.735, 1.020), (0.700, 1.062), (0.560, 1.062), (0.640, 1.010), (0.725, 0.990)], 0.012)
    panel("snorkel foot", "black plastic", flat(-0.880), foot, RIGHT, roll=0.003, deep=0.03, cell=0.02)
    for x, y, z in ((-0.905, -0.155, 1.140), (-0.880, 0.700, 1.025)):
        turned("snorkel bolt", "gloss black", (x, y, z), RIGHT, [(-0.004, 0.017), (0.002, 0.017), (0.004, 0.014), (0.001, 0.010), (0.001, 0.0)], 24)
    # The pipe: its middle, and how wide it is along the post and across it.
    stations = np.array([(-0.835, 0.655, 1.205, 0.088, 0.045), (-0.832, 0.690, 1.275, 0.072, 0.046), (-0.812, 0.765, 1.400, 0.056, 0.046), (-0.785, 0.850, 1.540, 0.050, 0.045), (-0.758, 0.930, 1.660, 0.049, 0.045), (-0.745, 0.972, 1.730, 0.048, 0.045), (-0.742, 0.985, 1.790, 0.045, 0.045)])
    t = np.linspace(0, 1, 40)
    line = np.stack([np.interp(t, np.linspace(0, 1, len(stations)), stations[:, k]) for k in range(5)], 1)
    for _ in range(6):
        line[1:-1] = (line[:-2] + 2 * line[1:-1] + line[2:]) / 4
    way = np.gradient(line[:, :3], axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    across = np.cross(way, (1.0, 0, 0))  # in the plane of the side, square to the pipe
    across /= np.linalg.norm(across, axis=1)[:, None]
    other = np.cross(across, way)
    turn = np.linspace(0, 2 * np.pi, 28, endpoint=False)
    c, s = [np.sign(f(turn)) * np.abs(f(turn)) ** 0.75 for f in (np.cos, np.sin)]
    places = (line[:, None, :3] + across[:, None] * (line[:, 3, None] * c)[..., None] + other[:, None] * (line[:, 4, None] * s)[..., None]).reshape(-1, 3)
    faces = [(i * 28 + j, i * 28 + (j + 1) % 28, (i + 1) * 28 + (j + 1) % 28, (i + 1) * 28 + j) for i in range(39) for j in range(28)]
    keep("snorkel", "black plastic", places, outside(places, faces), None)
    turned("snorkel head", "black plastic", line[-1, :3], UP, [(-0.030, 0.044), (-0.012, 0.050), (0.0, 0.050), (0.004, 0.078), (0.028, 0.080), (0.030, 0.092), (0.038, 0.094), (0.050, 0.076), (0.056, 0.070), (0.108, 0.053), (0.128, 0.046), (0.133, 0.036), (0.134, 0.0)], 48)
    for k in range(8):  # ribs on its cap
        a = k * np.pi / 4 + 0.2
        ends = [line[-1, :3] + (r * np.cos(a), r * np.sin(a), z) for r, z in ((0.0735, 0.050), (0.0545, 0.108))]
        sweep("snorkel head's rib", "black plastic", ends, [(-0.004, -0.003), (0.004, -0.003), (0.003, 0.003), (-0.003, 0.003)], (np.cos(a), np.sin(a), 0.3))


def antenna():
    sweep("antenna", "black plastic", [(0.775, 0.60, 1.25), (0.775, 0.66, 1.60), (0.775, 0.74, 1.98)], ring(0.0022, 6), (0, 1, 0))


def broad_mirrors():
    """The wagon's: a tall shell on a foot at the door's edge."""
    shell = rounded([(0.900, 1.272), (1.060, 1.290), (1.072, 1.500), (1.045, 1.520), (0.925, 1.515), (0.900, 1.480)], [0.02, 0.03, 0.035, 0.03, 0.03, 0.03])
    bowl = lambda xz: np.column_stack([xz[:, 0], 0.920 + 0.9 * (xz[:, 0] - 0.985) ** 2 + 0.5 * (xz[:, 1] - 1.40) ** 2, xz[:, 1]])  # noqa: E731
    panel("mirror", "black plastic", bowl, shell, (0, -1, 0), roll=0.022, deep=0.105, cell=0.02, mirror=True)
    low = rounded([(0.903, 1.279), (1.058, 1.296), (1.060, 1.330), (0.903, 1.316)], 0.008)
    panel("mirror's foot shell", "black plastic", bowl, low, (0, -1, 0), roll=0.003, deep=0.03, sunk=-0.003, cell=0.02, mirror=True)
    box("mirror glass", "mirror", (0.914, 1.012, 1.292), (1.054, 1.020, 1.504), 0.018, True)
    box("mirror back", "black plastic", (0.902, 0.975, 1.276), (1.066, 1.014, 1.516), 0.018, True)
    box("mirror foot", "black plastic", (0.835, 0.915, 1.205), (0.940, 0.995, 1.285), 0.014, True)


def rod_mirrors():
    """The ute's: flat boxes on bent rods, so that they look past a wide tray."""
    path = np.array([(0.850, 0.965, 1.290), (0.985, 0.968, 1.296), (1.050, 0.970, 1.292), (1.082, 0.970, 1.262), (1.070, 0.970, 1.222), (0.985, 0.970, 1.150), (0.905, 0.968, 1.090), (0.850, 0.965, 1.070)])
    t = np.linspace(0, 1, 50)
    path = np.stack([np.interp(t, np.linspace(0, 1, len(path)), path[:, k]) for k in range(3)], 1)
    for _ in range(8):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    sweep("mirror rod", "gloss black", path, ring(0.0065, 12), (0, 1, 0), mirror=True)
    for z in (1.290, 1.070):
        box("mirror hinge", "gloss black", (0.835, 0.945, z - 0.016), (0.866, 0.985, z + 0.016), 0.004, True)
    turned("mirror pin", "chrome", (1.022, 0.970, 1.285), UP, [(0, 0.0055), (0.045, 0.0055)], 16, True)
    box("mirror", "black plastic", (0.910, 0.945, 1.318), (1.134, 0.990, 1.478), 0.014, True)
    box("mirror glass", "mirror", (0.918, 0.988, 1.326), (1.126, 0.9925, 1.470), 0.010, True)
