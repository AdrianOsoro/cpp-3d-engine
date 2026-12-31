"""What all cars of the 70 series share behind the nose: doors, windscreen, roof, seats, steps, frame and wheels."""
import numpy as np

from panels import box, grown, panel, ring, rounded, sweep, turned
from s70_skin import ARCH, CREASES, GAP, LEFT, SCREEN_HIGH, SCREEN_LOW, half_wide, roof, screen, side
from wheels import six_forks

TYRE, WIDE = 0.389, 0.262
FRONT_TRACK, REAR_TRACK = 1.555, 1.46
DOOR_BACK = [(2.16, 0.475), (2.33, 0.74), (2.50, 0.93), (2.615, 1.02), (2.615, 1.829)]  # the rear door's hind edge, from below


def window(name, skin, hole, facing, mirror=False, clear="glass", frame=0.016, lies=0.012):
    """Rubber round the hole, and the pane in it."""
    panel(name + " rubber", "black rubber", skin, grown(hole, 0.004), facing, [grown(hole, -frame)], roll=0.004, deep=0.012, sunk=0.004, mirror=mirror)
    panel(name + " pane", clear, skin, grown(hole, -frame + 0.004), facing, roll=0.001, deep=0.003, sunk=lies, mirror=mirror)


def doors():
    slope = (SCREEN_HIGH - SCREEN_LOW) / (SCREEN_HIGH - SCREEN_LOW)[1]
    lean = lambda z, off: SCREEN_LOW[0] + slope[0] * (z - SCREEN_LOW[1]) + off  # noqa: E731
    front = rounded([(0.705, 0.475), (1.742, 0.475), (1.742, 1.829), (lean(1.829, 0.118), 1.829), (lean(1.30, 0.10), 1.30), (0.705, 1.265)], [0.05, 0.03, 0.03, 0.06, 0.05, 0.012])
    rear = rounded([(1.742, 0.475), *DOOR_BACK, (1.742, 1.829)], [0.03, 0.025, 0.25, 0.12, 0.05, 0.05, 0.03])
    front_glass = rounded([(lean(1.30, 0.175), 1.300), (1.665, 1.300), (1.665, 1.755), (lean(1.755, 0.16), 1.755)], [0.025, 0.03, 0.035, 0.05])
    rear_glass = rounded([(1.815, 1.300), (2.545, 1.300), (2.520, 1.755), (1.815, 1.755)], [0.03, 0.05, 0.05, 0.035])
    for name, line, hole in (("front door", front, front_glass), ("rear door", rear, rear_glass)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], creases=CREASES, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass")
    box("rear window bar", "black rubber", (0.732, 2.265, 1.31), (0.748, 2.285, 1.75), 0.003, True, (-12.5, "Y"))
    for y in (1.58, 2.46):  # handles in their hollows
        panel("handle hollow", "black plastic", side, rounded([(y - 0.075, 1.085), (y + 0.065, 1.085), (y + 0.065, 1.135), (y - 0.075, 1.135)], 0.012), LEFT, roll=0.002, sunk=-0.0015, mirror=True)
        box("handle", "chrome", (0.829, y - 0.062, 1.100), (0.848, y + 0.052, 1.128), 0.006, True)
    turned("lock", "chrome", (0.826, 1.50, 1.165), LEFT, [(0, 0.011), (0.004, 0.011), (0.006, 0.009), (0.006, 0)], 20, True)


def windscreen():
    t = np.linspace(0, 1, 12)
    at = SCREEN_LOW + t[:, None] * (SCREEN_HIGH - SCREEN_LOW)
    rim = half_wide(at[:, 1]) - 0.030
    line = rounded([*zip(rim, t), *zip(-rim[::-1], t[::-1])], [0.05, *[1.0] * 10, 0.05, 0.05, *[1.0] * 10, 0.05], 0.05)
    hole = rounded([(rim[0] - 0.050, 0.075), (rim[-1] - 0.045, 0.945), (-rim[-1] + 0.045, 0.945), (-rim[0] + 0.050, 0.075)], [0.05, 0.05, 0.05, 0.05], 0.05)
    ahead = (0, -1, 0.9)
    panel("screen frame", "paint", screen, line, ahead, [hole], cell=0.08)
    panel("screen rubber", "black rubber", screen, grown(hole, 0.006), ahead, [grown(hole, -0.022)], roll=0.003, sunk=-0.002, cell=0.08)
    panel("screen pane", "glass", screen, grown(hole, -0.018), ahead, roll=0.001, deep=0.003, sunk=0.004, cell=0.08)
    # The post beside it, round, up to the roof.
    ends = np.stack([half_wide(at[:, 1]) - 0.027, at[:, 0] + 0.062, at[:, 1]], 1)
    sweep("front post", "paint", ends[1:], ring(0.030, 16), (0, 1, 0), mirror=True)
    for pivot in (0.50, -0.06):  # the wipers rest on the glass
        lies = screen(np.array([(pivot, 0.03), (pivot - 0.33, 0.085), (pivot - 0.12, 0.070), (pivot - 0.56, 0.095)])) + (0, -0.011, 0.012)
        sweep("wiper", "black plastic", [lies[0], (lies[0] + lies[1]) / 2 + (0, -0.008, 0.008), lies[1]], ring(0.0055, 8), (0, -1, 1))
        sweep("wiper blade", "black rubber", [lies[2], (lies[2] + lies[3]) / 2, lies[3]], [(-0.004, -0.011), (0.004, -0.011), (0.005, 0.006), (-0.005, 0.006)], (0, -0.73, 0.68))
    panel("cowl", "black plastic", lambda uv: np.stack([uv[:, 0], uv[:, 1], 1.272 + 0.012 * (1 - (uv[:, 0] / 0.75) ** 2) + 0.3 * np.maximum(uv[:, 1] - 0.66, 0)], 1), rounded([(-0.735, 0.612), (0.735, 0.612), (0.735, 0.70), (-0.735, 0.70)], 0.01), (0, 0, 1))


def top(back):
    """The roof, with the rain gutters along it, and its lining. `back`: where it ends."""
    skin = lambda uv: roof(uv, back)  # noqa: E731
    line = rounded([(-0.715, 1.135), (0.715, 1.135), (0.715, back), (-0.715, back)], 0.05)
    panel("roof", "paint", skin, line, (0, 0, 1), cell=0.03)
    ys = np.linspace(1.15, back - 0.045, 20)
    sweep("gutter", "paint", np.stack([np.full(20, 0.694), ys, 1.836 - 0.045 * np.clip((1.38 - ys) / 0.26, 0, 1) ** 2 - 0.02 * np.clip((ys - back + 0.185) / 0.2, 0, 1) ** 2], 1), [(-0.010, -0.008), (0.012, -0.008), (0.014, 0.004), (0.010, 0.004), (0.009, -0.003), (-0.010, 0.0)], mirror=True)
    strip = rounded([(1.26, 1.826), (back - 0.10, 1.826), (back - 0.12, 1.872), (1.30, 1.872)], 0.004)
    panel("under the gutter", "paint", side, strip, LEFT, roll=0.002, sunk=0.010, mirror=True)
    panel("ceiling", "trim light", skin, rounded([(-0.64, 1.20), (0.64, 1.20), (0.64, back - 0.065), (-0.64, back - 0.065)], 0.03), (0, 0, -1), sunk=-0.03)


def inside_cab():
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
    box("mirror within", "black plastic", (-0.12, 1.12, 1.70), (0.12, 1.15, 1.77), 0.012)


def flare(arch, middle):
    """The black edge over a wheel. `arch`: the opening in the side, from its foot at the back over the top to the front; `middle`: roughly the hub."""
    edge = rounded([*arch, (arch[-1][0], 0.40), (arch[0][0] + 0.02, 0.40)], [0.03, *[0.13] * (len(arch) - 2), 0.02, 0, 0], 0.02)
    edge = edge[edge[:, 1] > 0.485]
    edge = np.roll(edge, -int(np.argmax(np.linalg.norm(np.roll(edge, 1, 0) - edge, axis=1))), 0)
    out = edge - np.array(middle)
    out = np.column_stack([np.zeros(len(out)), out / np.linalg.norm(out, axis=1)[:, None]])
    path = side(edge)
    if np.cross(np.gradient(path, axis=0)[5], out[5])[0] < 0:
        path, out = path[::-1], out[::-1]
    sweep("flare", "black plastic", path, [(-0.012, -0.050), (0.055, -0.012), (0.066, 0.0), (0.066, 0.012), (0.050, 0.028), (-0.004, 0.082), (-0.012, 0.082)], out, mirror=True)


def outside_parts(step_to):
    flare(ARCH, (0.02, 0.45))
    box("flap", "black rubber", (0.62, 0.505, 0.26), (0.885, 0.517, 0.60), 0.004, True)
    box("wheel house front", "dark", (0.40, -0.42, 0.88), (0.80, 0.50, 0.92), 0.01, True)
    box("wheel house within", "dark", (0.40, -0.60, 0.55), (0.45, 0.52, 1.10), 0.01, True)
    # Step below the doors.
    box("step", "black plastic", (0.70, 0.60, 0.415), (0.885, step_to, 0.455), 0.012, True)
    for y in np.linspace(0.75, step_to - 0.15, 6):
        box("step grip", "black rubber", (0.76, y - 0.10, 0.450), (0.875, y + 0.10, 0.460), 0.004, True)
    # Mirrors on their arms.
    box("mirror", "black plastic", (0.905, 0.93, 1.285), (1.065, 1.035, 1.520), 0.030, True)
    box("mirror glass", "mirror", (0.920, 1.030, 1.302), (1.050, 1.0385, 1.505), 0.018, True)
    sweep("mirror arm", "black plastic", [(0.80, 0.955, 1.255), (0.865, 0.965, 1.268), (0.95, 0.985, 1.31)], ring(0.024, 14), (0, 1, 0), mirror=True)
    # The snorkel, up the right post.
    box("snorkel box", "black plastic", (-0.895, 0.16, 1.055), (-0.815, 0.74, 1.150), 0.020)
    low, high = np.array([-0.850, 0.70, 1.11]), np.array([-0.715, 1.175, 1.83])
    path = np.array([(-0.850, 0.60, 1.10), low, low + (0.004, 0.055, 0.075), low + (high - low) * 0.5 + (-0.008, -0.01, 0), high, high + (0, 0.02, 0.075)])
    t = np.linspace(0, 1, 30)
    path = np.stack([np.interp(t, np.linspace(0, 1, 6), path[:, k]) for k in range(3)], 1)
    for _ in range(3):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    sweep("snorkel", "black plastic", path, ring(0.038, 20, 0.92), (0, 1, 0))
    top = path[-1]
    turned("snorkel head", "black plastic", top - (0, 0, 0.012), (0, 0, 1), [(0, 0.045), (0.004, 0.074), (0.020, 0.077), (0.026, 0.062), (0.085, 0.052), (0.098, 0.044), (0.102, 0.0)], 40)
    # Antenna.
    sweep("antenna", "black plastic", [(0.775, 0.60, 1.25), (0.775, 0.66, 1.60), (0.775, 0.74, 1.98)], ring(0.0022, 6), (0, 1, 0))


def below(axles, back, crosses):
    """Frame, axles, springs: seen from the side and from afar only."""
    for x in (0.40,):
        box("frame", "dark metal", (x - 0.035, -0.80, 0.52), (x + 0.035, back, 0.66), 0.008, True)
    for y in (-0.62, 0.55, 1.5, *crosses):
        sweep("cross piece", "dark metal", [(-0.40, y, 0.59), (0.40, y, 0.59)], ring(0.04, 12))
    for y, track, off in ((0.0, FRONT_TRACK, 0.18), (axles, REAR_TRACK, 0.0)):
        sweep("axle", "dark metal", [(-track / 2 + 0.05, y, TYRE), (track / 2 - 0.05, y, TYRE)], ring(0.045, 16))
        turned("differential", "dark metal", (off, y - 0.15, TYRE), (0, 1, 0), [(0, 0.0), (0.02, 0.09), (0.09, 0.145), (0.20, 0.145), (0.27, 0.09), (0.29, 0.0)], 28)
    sweep("prop shaft", "dark metal", [(0, 1.6, 0.55), (0, axles - 0.1, 0.41)], ring(0.036, 14), (0, 0, 1))
    sweep("track rod", "dark metal", [(-0.62, -0.17, 0.40), (0.62, -0.17, 0.40)], ring(0.016, 10))
    turned("coil", "dark metal", (0.50, 0.0, 0.42), (0, 0, 1), [(0.03 * k, 0.066 if k % 2 else 0.052) for k in range(13)], 24, True)
    for k in range(4):
        half = 0.62 - 0.12 * k
        ys = np.linspace(-half, half, 15)
        sweep("leaf spring", "dark metal", np.stack([np.full(15, 0.52), axles + ys, 0.475 - 0.010 * k + 0.24 * ys ** 2], 1), [(-0.033, -0.004), (0.033, -0.004), (0.033, 0.004), (-0.033, 0.004)], mirror=True)
    box("engine and gears", "dark", (-0.30, -0.45, 0.50), (0.30, 1.75, 0.72), 0.05)


def wheels(axles):
    for y, track in ((0.0, FRONT_TRACK), (axles, REAR_TRACK)):
        for side_ in (1, -1):
            six_forks(np.array([side_ * track / 2, y, TYRE]), side_, TYRE, WIDE)
