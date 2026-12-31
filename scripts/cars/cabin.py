"""What lies behind the skin of any car with a frame and two rows of seats: windows in their rubber, the cabin, the frame below."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import box, grown, panel, ring, sweep, turned


def moved(by, build):
    """Whatever `build` makes, so much further on."""
    before = set(bpy.data.objects)
    build()
    for one in set(bpy.data.objects) - before:
        one.data.transform(Matrix.Translation([float(x) for x in by]))


def window(name, skin, hole, facing, mirror=False, clear="glass", frame=0.016, lies=0.012):
    """Rubber round the hole, and the pane in it."""
    panel(name + " rubber", "black rubber", skin, grown(hole, 0.004), facing, [grown(hole, -frame)], roll=0.004, deep=0.012, sunk=0.004, mirror=mirror)
    panel(name + " pane", clear, skin, grown(hole, -frame + 0.004), facing, roll=0.001, deep=0.003, sunk=lies, mirror=mirror)


def inside_cab(mirror=(0, 1.135, 1.735)):
    """Floor, dashboard, seats and steering wheel, where a car of the 70 series has them. For others: see moved()."""
    box("floor", "dark", (-0.77, 0.55, 0.47), (0.77, 2.74, 0.56), 0.01)
    box("fire wall", "dark", (-0.76, 0.52, 0.50), (0.76, 0.60, 1.24), 0.01)
    box("dashboard", "trim", (-0.76, 0.66, 1.02), (0.76, 1.00, 1.265), 0.05)
    box("dials", "trim", (-0.58, 0.80, 1.20), (-0.20, 1.02, 1.315), 0.035)
    box("console", "trim", (-0.13, 0.80, 0.55), (0.13, 1.75, 0.86), 0.04)
    for x in (-0.40, 0.40):
        for y, name in ((1.36, "front"), (2.20, "rear")):
            box(name + " seat", "cloth", (x - 0.25, y - 0.27, 0.70), (x + 0.25, y + 0.24, 0.90), 0.06)
            box(name + " back", "cloth", (x - 0.25, y + 0.16, 0.82), (x + 0.25, y + 0.32, 1.44), 0.065, turn=(-11, "X"))
            box(name + " head rest", "cloth", (x - 0.13, y + 0.26, 1.46), (x + 0.13, y + 0.36, 1.63), 0.045, turn=(-8, "X"))
    # The driver sits on the right, as in Australia.
    t = np.linspace(0, 2 * np.pi, 40, endpoint=False)
    lean = np.radians(28)
    wheel = np.array([-0.39, 1.05, 1.20]) + 0.185 * np.stack([np.cos(t), np.sin(t) * np.sin(lean), np.sin(t) * np.cos(lean)], 1)
    sweep("steering wheel", "black plastic", wheel, ring(0.014, 10), (0, -np.cos(lean), np.sin(lean)), True)
    sweep("steering column", "black plastic", [(-0.39, 1.06, 1.20), (-0.39, 0.84, 1.08)], ring(0.05, 16))
    for a in (0, 2.4, 3.9, np.pi):
        sweep("spoke", "black plastic", [(-0.39, 1.05, 1.20), np.array([-0.39, 1.05, 1.20]) + 0.18 * np.array([np.cos(a), np.sin(a) * np.sin(lean), np.sin(a) * np.cos(lean)])], ring(0.013, 8))
    x, y, z = mirror
    box("mirror within", "black plastic", (x - 0.12, y - 0.015, z - 0.035), (x + 0.12, y + 0.015, z + 0.035), 0.012)


def below(axles, back, crosses, tracks, tyre):
    """Frame, axles, springs: seen from the side and from afar only. `tracks`: from wheel to wheel, front and rear."""
    for x in (0.40,):
        box("frame", "dark metal", (x - 0.035, -0.80, 0.52), (x + 0.035, back, 0.66), 0.008, True)
    for y in (-0.62, 0.55, 1.5, *crosses):
        sweep("cross piece", "dark metal", [(-0.40, y, 0.59), (0.40, y, 0.59)], ring(0.04, 12))
    for y, track, off in ((0.0, tracks[0], 0.18), (axles, tracks[1], 0.0)):
        sweep("axle", "dark metal", [(-track / 2 + 0.05, y, tyre), (track / 2 - 0.05, y, tyre)], ring(0.045, 16))
        turned("differential", "dark metal", (off, y - 0.15, tyre), (0, 1, 0), [(0, 0.0), (0.02, 0.09), (0.09, 0.145), (0.20, 0.145), (0.27, 0.09), (0.29, 0.0)], 28)
    sweep("prop shaft", "dark metal", [(0, 1.6, 0.55), (0, axles - 0.1, 0.41)], ring(0.036, 14), (0, 0, 1))
    sweep("track rod", "dark metal", [(-0.62, -0.17, 0.40), (0.62, -0.17, 0.40)], ring(0.016, 10))
    turned("coil", "dark metal", (0.50, 0.0, 0.42), (0, 0, 1), [(0.03 * k, 0.066 if k % 2 else 0.052) for k in range(13)], 24, True)
    for k in range(4):
        half = 0.62 - 0.12 * k
        ys = np.linspace(-half, half, 15)
        sweep("leaf spring", "dark metal", np.stack([np.full(15, 0.52), axles + ys, 0.475 - 0.010 * k + 0.24 * ys ** 2], 1), [(-0.033, -0.004), (0.033, -0.004), (0.033, 0.004), (-0.033, 0.004)], mirror=True)
    box("engine and gears", "dark", (-0.30, -0.45, 0.50), (0.30, 1.75, 0.72), 0.05)
