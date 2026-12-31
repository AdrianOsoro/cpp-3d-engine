"""What all cars of the 70 series share behind the nose: doors, windscreen, roof, seats, and what is round the front wheels."""
import numpy as np

from cabin import window
from panels import box, grown, panel, ring, rounded, sweep, turned
from s70_skin import ARCH, CREASES, GAP, LEFT, SCREEN_HIGH, SCREEN_LOW, half_wide, roof, screen, side, wing

TYRE, WIDE = 0.389, 0.262
FRONT_TRACK, REAR_TRACK = 1.555, 1.46
DOOR_BACK = [(2.16, 0.475), (2.33, 0.74), (2.50, 0.93), (2.615, 1.02), (2.615, 1.829)]  # the rear door's hind edge, from below


def doors(hind=DOOR_BACK):
    slope = (SCREEN_HIGH - SCREEN_LOW) / (SCREEN_HIGH - SCREEN_LOW)[1]
    lean = lambda z, off: SCREEN_LOW[0] + slope[0] * (z - SCREEN_LOW[1]) + off  # noqa: E731
    front = rounded([(0.705, 0.475), (1.742, 0.475), (1.742, 1.829), (lean(1.829, 0.118), 1.829), (lean(1.30, 0.10), 1.30), (0.705, 1.265)], [0.05, 0.03, 0.03, 0.06, 0.05, 0.012])
    rear = rounded([(1.742, 0.475), *hind, (1.742, 1.829)], [0.03, 0.025, *[0.12] * (len(hind) - 3), 0.012 if len(hind) > 5 else 0.05, 0.05, 0.03])
    front_glass = rounded([(lean(1.30, 0.175), 1.300), (1.665, 1.300), (1.665, 1.755), (lean(1.755, 0.16), 1.755)], [0.025, 0.03, 0.035, 0.05])
    rear_glass = rounded([(1.815, 1.300), (2.545, 1.300), (2.520, 1.755), (1.815, 1.755)], [0.03, 0.05, 0.05, 0.035])
    for name, line, hole in (("front door", front, front_glass), ("rear door", rear, rear_glass)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], creases=CREASES, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.011)
    box("rear window bar", "black rubber", (0.732, 2.265, 1.31), (0.748, 2.285, 1.75), 0.003, True, (-12.5, "Y"))
    for y in (1.525, 2.490):  # handles in their hollows
        panel("handle hollow", "black plastic", side, rounded([(y - 0.075, 1.085), (y + 0.065, 1.085), (y + 0.065, 1.135), (y - 0.075, 1.135)], 0.012), LEFT, roll=0.002, sunk=-0.0015, mirror=True)
        box("handle", "chrome", (0.829, y - 0.062, 1.100), (0.848, y + 0.052, 1.128), 0.006, True)
    turned("lock", "chrome", (0.826, 1.586, 1.172), LEFT, [(0, 0.011), (0.004, 0.011), (0.006, 0.009), (0.006, 0)], 20, True)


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


def flare(arch, middle, skin=side, foot=0.485):
    """The black rubber over a wheel. `arch`: the opening in the side, from its foot at the back over the top to the front; `middle`: roughly the hub;
    `skin`: what it lies on; `foot`: how far down it reaches at the front."""
    edge = rounded([*arch, (arch[-1][0], 0.40), (arch[0][0] + 0.02, 0.40)], [0.03, *[0.13] * (len(arch) - 2), 0.02, 0, 0], 0.02)
    edge = edge[edge[:, 1] > np.where(edge[:, 0] < middle[0], foot, 0.485)]
    edge = np.roll(edge, -int(np.argmax(np.linalg.norm(np.roll(edge, 1, 0) - edge, axis=1))), 0)
    out = edge - np.array(middle)
    out = np.column_stack([np.zeros(len(out)), out / np.linalg.norm(out, axis=1)[:, None]])
    path = skin(edge)
    if np.cross(np.gradient(path, axis=0)[5], out[5])[0] < 0:
        path, out = path[::-1], out[::-1]
    square = out.copy()  # at the front it is cut off level, and stays as wide as it was
    out[:, 2] *= np.where(path[:, 1] < middle[0], np.clip((path[:, 2] - foot) / 0.10, 0, 1), 1)
    out /= np.sum(out * square, axis=1)[:, None]
    sweep("flare", "black plastic", path, [(-0.030, -0.078), (0.028, -0.078), (0.036, -0.070), (0.044, -0.030), (0.043, -0.020), (0.006, 0.033), (0.002, 0.035), (-0.012, 0.035)], out, mirror=True, slanted=True)


def front_arches():
    flare(ARCH, (0.02, 0.45), wing, 0.802)
    box("flap", "black rubber", (0.62, 0.505, 0.26), (0.885, 0.517, 0.60), 0.004, True)
    box("wheel house front", "dark", (0.40, -0.36, 0.955), (0.84, 0.47, 0.985), 0.01, True)
    box("wheel house within", "dark", (0.40, -0.60, 0.55), (0.45, 0.52, 1.10), 0.01, True)
