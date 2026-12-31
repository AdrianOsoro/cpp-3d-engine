"""What all cars of the 70 series share behind the nose: doors, windscreen, roof, seats, and what is round the front wheels."""
import numpy as np

from cabin import window
from panels import box, grown, panel, ring, rounded, sweep, turned
from s70_skin import ARCH, CREASES, FRONT_SEAM, GAP, LEFT, SCREEN_HIGH, SCREEN_LOW, half_wide, roof, screen, side, wing

TYRE, WIDE = 0.389, 0.262
FRONT_TRACK, REAR_TRACK = 1.555, 1.46
SEAM = [(1.782, 0.475), (1.774, 0.541), (1.761, 0.627), (1.749, 0.740), (1.741, 0.888), (1.743, 1.009), (1.748, 1.131), (1.763, 1.241)]  # between the doors, from below
POST = [(1.701, 1.244), (1.793, 1.244), (1.815, 1.792), (1.7585, 1.792)]  # above it a painted post stands between them
DOOR_BACK = [(2.16, 0.475), (2.33, 0.74), (2.50, 0.93), (2.615, 1.02), (2.615, 1.792)]  # the rear door's hind edge, from below


def doors(hind=DOOR_BACK):
    slope = (SCREEN_HIGH - SCREEN_LOW) / (SCREEN_HIGH - SCREEN_LOW)[1]
    lean = lambda z, off: SCREEN_LOW[0] + slope[0] * (z - SCREEN_LOW[1]) + off  # noqa: E731
    front = [*SEAM, POST[0], POST[3], (lean(1.792, 0.118), 1.792), (lean(1.27, 0.115), 1.27), *FRONT_SEAM[::-1]]
    front = rounded(front, [0.03, *[0.2] * 6, 0.003, 0.003, 0.004, 0.06, 0.03, 0.006, 0.02, 0.006, 0.006, *[0.1] * 3, 0.05])
    rear = [*SEAM[::-1], *hind, POST[2], POST[1]]
    rear = rounded(rear, [0.003, *[0.2] * 6, 0.03, 0.025, *[0.12] * (len(DOOR_BACK) - 3), *[0.006] * (len(hind) - len(DOOR_BACK)), 0.012, 0.006, 0.004, 0.003])
    front_glass = rounded([(lean(1.256, 0.190), 1.256), (1.671, 1.256), (1.717, 1.747), (lean(1.747, 0.145), 1.747)], [0.025, 0.018, 0.018, 0.05])
    rear_glass = rounded([(1.823, 1.256), (2.578, 1.256), (2.523, 1.747), (1.851, 1.747)], 0.018)
    for name, line, hole in (("front door", front, front_glass), ("rear door", rear, rear_glass)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], creases=CREASES, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.011)
    panel("post between the doors", "paint", side, grown(rounded(POST, 0.002), -GAP), LEFT, sunk=0.002, mirror=True)
    zs = np.linspace(1.262, 1.742, 8)  # the rear window's hind part slides behind this bar
    bar = side(np.column_stack([2.2735 + 0.0637 * (zs - 1.253), zs])) - (0.009, 0, 0)
    sweep("rear window bar", "black rubber", bar, [(-0.0085, -0.004), (0.0085, -0.004), (0.0085, 0.004), (-0.0085, 0.004)], LEFT, mirror=True)
    for y in (1.549, 2.513):
        door_handle(y, 1.0775)
    turned("lock", "chrome", (0.829, 1.610, 1.148), LEFT, [(0, 0.011), (0.004, 0.011), (0.006, 0.009), (0.006, 0)], 20, True)


def door_handle(y, z):
    """A bright frame, in it the flap one pulls, and below it a hollow for the fingers."""
    (at, above, behind) = side(np.array([(y, z), (y, z + 0.02), (y + 0.02, z)]))
    flat = lambda uv: at + (uv[:, :1] - y) * (behind - at) / 0.02 + (uv[:, 1:] - z) * (above - at) / 0.02  # noqa: E731
    whole = lambda a, b, c, d, r: rounded([(y + a, z + b), (y + c, z + b), (y + c, z + d), (y + a, z + d)], r)  # noqa: E731
    panel("handle hollow", "paint", side, whole(-0.070, -0.040, 0.072, -0.012, 0.012), LEFT, roll=0.008, sunk=-0.002, deep=0.004, cell=0.012, mirror=True)
    panel("handle frame", "chrome", flat, whole(-0.081, -0.0195, 0.081, 0.0195, 0.004), LEFT, roll=0.0045, sunk=-0.012, deep=0.014, cell=0.012, mirror=True)
    panel("handle gap", "dark", flat, whole(-0.0515, -0.0160, 0.0535, 0.0135, 0.003), LEFT, roll=0.0005, sunk=-0.0125, deep=0.001, mirror=True)
    panel("handle", "chrome", flat, whole(-0.0495, -0.0140, 0.0515, 0.0115, 0.003), LEFT, roll=0.004, sunk=-0.0170, deep=0.006, cell=0.012, mirror=True)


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
    lead = [(x, 1.065 + 0.040 * (x / 0.7) ** 2) for x in np.linspace(-0.715, 0.715, 15)]
    line = rounded([*lead, (0.715, back), (-0.715, back)], [0.05, *[0.3] * 13, 0.05, 0.05, 0.05])
    panel("roof", "paint", skin, line, (0, 0, 1), cell=0.03)
    gutter(back)
    strip = rounded([(1.26, 1.789), (back - 0.06, 1.789), (back - 0.08, 1.830), (1.30, 1.830)], 0.004)
    panel("under the gutter", "paint", side, strip, LEFT, roll=0.002, sunk=0.010, mirror=True)
    panel("ceiling", "trim light", skin, rounded([(-0.62, 1.20), (0.62, 1.20), (0.62, back - 0.10), (-0.62, back - 0.10)], 0.03), (0, 0, -1), sunk=-0.03)


def gutter(back):
    """The rain gutter: along the side, round the hind corner, and as a lip over the cab's back."""
    ys, bend, xs = np.linspace(1.115, back - 0.050, 24), np.linspace(0, np.pi / 2, 9)[1:-1], np.linspace(0.644, 0.0, 10)
    side_ = np.column_stack([np.full(24, 0.694), ys, 1.797 - 0.034 * np.clip((1.30 - ys) / 0.20, 0, 1) ** 2])
    corner = np.column_stack([0.644 + 0.050 * np.cos(bend), back - 0.050 + 0.056 * np.sin(bend), np.full(7, 1.797)])
    behind = np.column_stack([xs, np.full(10, back + 0.006), 1.797 + 0.010 * (1 - (xs / 0.644) ** 2)])
    out = np.concatenate([np.tile([1.0, 0, 0], (24, 1)), np.column_stack([np.cos(bend), np.sin(bend), np.zeros(7)]), np.tile([0, 1.0, 0], (10, 1))])
    sweep("gutter", "paint", np.concatenate([side_, corner, behind]), [(-0.014, -0.008), (0.009, -0.008), (0.011, 0.004), (0.007, 0.004), (0.006, -0.003), (-0.014, 0.0)], out, mirror=True)


def rubber_flap(line, inner, outer, low):
    """What the rubber over a wheel ends in: a flap across the wheel's whole width. `line`: its hind face as (z, y), from below."""
    zs, ys = np.array(line, float).T
    hind = lambda xz: np.column_stack([xz[:, 0], np.interp(xz[:, 1], zs, ys), xz[:, 1]])  # noqa: E731
    shape = rounded([(inner, low), (outer, low), (outer, zs[-1]), (outer - 0.09, zs[-1]), (inner, zs[-1] - 0.10)], [0.02, 0.02, 0.004, 0.02, 0.03])
    panel("mud flap", "black plastic", hind, shape, (0, 1, 0), roll=0.003, deep=0.022, cell=0.03, mirror=True)


def flare(name, line, middle, skin=side, cuts=()):
    """The black rubber over a wheel. `line`: where its outer edge meets the paint, from its foot behind over the top to the front; `middle`: roughly the hub;
    `skin`: what it lies on. `cuts`: pairs of places between which it is parted, one on its outer edge and one nearer the hub: where a door opens."""
    line = np.array(line, float)
    edge = np.concatenate([[p + (q - p) * k / 6 for k in range(6)] for p, q in zip(line, line[1:])] + [[line[-1]]])
    for _ in range(14):
        edge[1:-1] = (edge[:-2] + 2 * edge[1:-1] + edge[2:]) / 4
    way = np.gradient(edge, axis=0)
    out = np.column_stack([way[:, 1], -way[:, 0]]) / np.linalg.norm(way, axis=1)[:, None]
    out *= np.where(np.sum(out * (edge - middle), axis=1) < 0, -1, 1)[:, None]
    # Its section, (out of the car, away from the hub): from the paint a broad face to a soft corner, and from there back in under it.
    section = rounded([(-0.012, 0.0), (0.0035, 0.0), (0.0075, -0.0035), (0.0400, -0.0440), (0.0330, -0.0620), (-0.0300, -0.1060), (-0.0300, -0.060)], [0, 0.0015, 0.004, 0.012, 0.012, 0.004, 0.0], 0.004)
    far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(edge, axis=0), axis=1))])
    ends = sorted([0, far[-1], *[far[int(np.argmin(np.linalg.norm(edge - outer, axis=1)))] for outer, _ in cuts]])
    slants = {far[int(np.argmin(np.linalg.norm(edge - outer, axis=1)))]: np.subtract(inner, outer) for outer, inner in cuts}
    for start, end in zip(ends, ends[1:]):  # 3 mm between two pieces
        at = np.linspace(start + 0.0015, end - 0.0015, max(int((end - start) / 0.012), 4))
        line, up = (np.column_stack([np.interp(at, far, what[:, k]) for k in (0, 1)]) for what in (edge, out))
        for place, one in ((start, 0), (end, -1)):
            if place in slants:  # parted along the line that was asked for, not square to the edge; the next few sections turn with it
                slant = -slants[place] / np.linalg.norm(slants[place])
                for k in range(6):
                    i, part = (k if one == 0 else -1 - k), 1 - k / 6
                    mixed = up[i] * (1 - part) + slant / (slant @ up[i]) * part
                    up[i] = mixed
        path, up = skin(line), np.column_stack([np.zeros(len(at)), up])
        if np.cross(np.gradient(path, axis=0)[1], up[1])[0] < 0:
            path, up = path[::-1], up[::-1]
        sweep(name, "black plastic", path, section, up, mirror=True, slanted=True)


def front_arches():
    line = [(0.583, 0.395), (0.566, 0.480), (0.549, 0.555), (0.530, 0.622), (0.451, 0.842), (0.402, 0.944), (0.360, 0.984), (0.300, 1.002), (0.233, 1.010), (0.065, 1.013), (-0.102, 1.010), (-0.219, 1.005), (-0.268, 0.995), (-0.317, 0.958), (-0.370, 0.891), (-0.424, 0.812)]
    flare("front flare", line, (0.02, 0.45), wing, [((0.5525, 0.543), (0.444, 0.543))])
    rubber_flap([(0.29, 0.575), (0.365, 0.583), (0.438, 0.573), (0.54, 0.550)], 0.62, 0.914, 0.295)
    box("wheel house front", "dark", (0.40, -0.36, 0.955), (0.84, 0.47, 0.985), 0.01, True)
    box("wheel house within", "dark", (0.40, -0.60, 0.55), (0.45, 0.52, 1.10), 0.01, True)
