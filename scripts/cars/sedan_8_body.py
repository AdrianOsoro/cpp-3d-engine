"""The sedan between its nose and its tail: doors, the band of windows, the side round them, roof, glass, mirrors, sills."""
import numpy as np

from cabin import window
from panels import box, circle, grown, keep, keep_ring, panel, ring, rounded, smooth, sweep, turned
from s70_skin import table
from sedan_8_nose import DOOR, FOOT, LEFT, houses
from sedan_8_skin import AXLES, DITCH, GAP, POST, ROOF_MIDDLE, TYRE, back_glass, dense, roof, roof_wide, screen, skin, up_to

ARCH = smooth([(2.440, 0.215), (2.438, 0.300), (2.445, 0.390), (2.468, 0.480), (2.522, 0.572), (2.605, 0.648), (2.705, 0.696), (2.815, 0.715), (2.925, 0.705), (3.025, 0.667), (3.110, 0.593), (3.170, 0.495), (3.205, 0.385), (3.220, 0.300), (3.226, 0.236)], 2)  # over the rear wheel, (u, v)
HIND = [(2.300, 0.289), (2.360, 0.325), (2.400, 0.411), (2.431, 0.510), (2.477, 0.596), (2.562, 0.688), (2.676, 0.806), (2.716, 0.858), (2.741, 0.928), (2.732, 1.012), (2.706, 1.085)]  # the rear door's hind edge
SPLIT = [(1.665, 0.279), (1.648, 0.393), (1.631, 0.508), (1.635, 0.650), (1.648, 0.793), (1.654, 0.850), (1.657, 0.900), (1.671, 0.985)]
# The band of windows, (y, z): its lower edge from the mirror to the rear tip, and its upper edge back again.
BELT = [(0.486, 0.962), (0.657, 0.943), (0.800, 0.932), (0.934, 0.930), (1.240, 0.944), (1.541, 0.958), (1.843, 0.972), (2.139, 0.983), (2.433, 0.999), (2.575, 1.029), (2.672, 1.064)]
TIP = [(2.706, 1.092), (2.712, 1.115), (2.690, 1.148)]
TOP = [(2.578, 1.236), (2.485, 1.291), (2.393, 1.337), (2.243, 1.367), (2.093, 1.377), (1.943, 1.381), (1.762, 1.381), (1.644, 1.377), (1.496, 1.367), (1.347, 1.346), (1.202, 1.308), (1.056, 1.252), (0.910, 1.187), (0.764, 1.107), (0.617, 1.024)]
BAND = rounded(up_to(np.concatenate([smooth(BELT, 3), smooth([BELT[-1], *TIP, TOP[0]], 3)[1:-1], smooth(TOP, 3)])), 0.004, 0.02)
PANES = {  # (y, z)
    "front": [(0.640, 0.957), (0.800, 0.948), (0.934, 0.946), (1.240, 0.959), (1.577, 0.974), (1.712, 1.356), (1.496, 1.347), (1.347, 1.325), (1.202, 1.287), (1.056, 1.230), (0.914, 1.166), (0.764, 1.086), (0.655, 1.022)],
    "rear": [(1.757, 0.983), (2.139, 0.998), (2.392, 1.012), (2.459, 1.292), (2.393, 1.316), (2.243, 1.346), (2.093, 1.357), (1.943, 1.360), (1.846, 1.359)],
    "quarter": [(2.412, 1.013), (2.575, 1.046), (2.665, 1.080), (2.688, 1.106), (2.672, 1.135), (2.572, 1.215), (2.479, 1.279)],
}


def pane(name):
    """Its outline in (u, v): the corners stay, all between them is one curve."""
    at = np.array(PANES[name])
    before, after = at - np.roll(at, 1, 0), np.roll(at, -1, 0) - at
    turn = np.abs(np.arctan2(before[:, 0] * after[:, 1] - before[:, 1] * after[:, 0], (before * after).sum(1)))
    corners = np.nonzero(turn > 0.6)[0]
    line = np.roll(np.vstack([at, at]), -corners[0], 0)
    ends = [*(corners - corners[0]), len(at)]
    return rounded(up_to(np.concatenate([smooth(dense(line[a:b + 1], 0.06), 2)[:-1] for a, b in zip(ends, ends[1:])])), 0.012, 0.02)


def doors():
    belt = up_to(BELT) - (0, 0.004)
    split = np.array([belt[(belt[:, 0] > 0.50) & (belt[:, 0] < 1.66)], belt[(belt[:, 0] > 1.69) & (belt[:, 0] < 2.68)]], object)
    front = rounded([*SPLIT[:-1], (1.6695, float(np.interp(1.670, *belt.T))), *split[0][::-1], (DOOR[-1][0] + 0.004, float(belt[0, 1])), *DOOR[-2::-1]], [0.012, *[0.3] * 6, 0.004, *[0.2] * len(split[0]), 0.004, *[0.3] * 6, 0.012], 0.02)
    rear = rounded([HIND[0], *HIND[1:-1], (2.700, float(np.interp(2.700, *belt.T))), *split[1][::-1], (1.6705, float(np.interp(1.670, *belt.T))), *SPLIT[-2::-1]], [0.05, 0.05, *[0.3] * 8, 0.006, *[0.2] * len(split[1]), 0.004, *[0.3] * 6, 0.012], 0.02)
    for name, line in (("front door", front), ("rear door", rear)):
        y, z = {"front door": (1.494, 0.858), "rear door": (2.497, 0.900)}[name]
        at = up_to([(y, z)])[0]
        size = np.array([0.058, 0.035])
        hollow = circle((0, 0), 1, 48) * size + at

        def bowl(uv, at=at, size=size):
            return skin(uv) - np.column_stack([0.016 * np.clip(1.12 - (((uv - at) / size) ** 2).sum(1), 0, 1) ** 0.6, np.zeros((len(uv), 2))])
        panel(name, "paint", skin, grown(line, -GAP), LEFT, [hollow], cell=0.0125, mirror=True)
        panel("handle hollow", "paint", bowl, grown(hollow, 0.002), LEFT, roll=0.001, sunk=0.001, cell=0.007, mirror=True)
        t = np.linspace(-1, 1, 24)
        base = skin(np.array([at]))[0]
        lean = 0.050 * t  # it follows the line in the door
        path = np.stack([np.full(24, base[0] - 0.012) + 0.040 * (1 - np.abs(t) ** 5), y + 0.128 * t, z - 0.004 + 0.12 * lean], 1)
        sweep("handle", "paint", path, ring(0.0165, 20, 0.62), LEFT, mirror=True)
    # Dark behind all gaps, and what one sees of the doors from within.
    shell = rounded([*up_to([(0.52, 0.300), (2.250, 0.310), (2.420, 0.560), (2.690, 0.830), (2.730, 1.030), (2.735, 1.130), (2.700, 1.190), (2.490, 1.320), (2.240, 1.378), (1.760, 1.390), (1.340, 1.352), (0.910, 1.190), (0.610, 1.022), (0.520, 0.950)])], 0.02)
    holes = [grown(pane(name), -0.012) for name in PANES]
    panel("liner", "dark", skin, shell, LEFT, holes, sunk=0.026, cell=0.03, mirror=True)
    panel("liner within", "trim", skin, shell, (-1, 0, 0), holes, sunk=-0.030, cell=0.03, mirror=True)


def windows():
    holes = [grown(pane(name), 0.0) for name in PANES]
    panel("window band", "gloss black", skin, grown(BAND, -0.004), LEFT, holes, roll=0.002, deep=0.008, sunk=0.003, cell=0.018, mirror=True)
    for name, hole in zip(PANES, holes):
        window(name + " window", skin, hole, LEFT, True, "glass" if name == "front" else "dark glass", frame=0.006, lies=0.007)
    # One bright line all round it.
    at = grown(BAND, -0.0065)
    path = skin(at)
    n = np.cross(skin(at + (1e-3, 0)) - skin(at - (1e-3, 0)), skin(at + (0, 1e-3)) - skin(at - (0, 1e-3)))
    n *= (np.where(n[:, 0] < 0, -1, 1) / np.linalg.norm(n, axis=1))[:, None]
    sweep("bright line", "chrome", path - n * 0.001, [(-0.0055, -0.004), (0.0055, -0.004), (0.0045, 0.0025), (-0.0045, 0.0025)], n, closed=True, mirror=True)
    y = np.linspace(0, 1, 8)[:, None]
    a, b = up_to([(1.668, 0.976), (1.774, 1.366)])
    bow = np.column_stack([-0.012 * np.sin(np.pi * y[:, 0]), np.zeros(8)])
    sweep("gap in the band", "dark", skin(a + (b - a) * y + bow) - (0.0025, 0, 0), [(-0.002, -0.004), (0.002, -0.004), (0.002, 0.0015), (-0.002, 0.0015)], LEFT, mirror=True)


def side_edge():
    """(u, v) where the car's side ends at the top: at the windscreen, the roof, the rear window."""
    post = [(y, z) for _, y, z in POST]
    return post, [(y, z) for y, _, z in DITCH[2:-1]]


def around():
    """The car's side round doors and windows, in one piece from the foot of the windscreen to the tail, as it is pressed."""
    from sedan_8_tail import LAMP_LOW, LAMP_TOP, LID_SEAM, SEAM
    post, ditch = side_edge()
    upper = up_to(np.concatenate([smooth(post, 2), smooth(ditch, 2)]))
    behind = [(2.770, 1.413), (2.800, 1.366), (2.920, 1.303), (3.060, 1.254), (3.200, 1.211), (3.310, 1.192), (3.385, 1.196)]
    band = grown(BAND, GAP)
    first = int(np.argmin(np.abs(band[:, 0] - 0.482) + np.abs(band[:, 1] - band[:, 1].min()) * 0.01))
    tip = int(np.argmin(np.hypot(*(band - np.array([[2.706, up_to([(2.706, 1.088)])[0, 1]]])).T)))
    band = np.roll(band, -first, 0)
    tip = (tip - first) % len(band)
    over = band[tip:]  # from the rear tip along the top to the mirror
    arch = [(u, v) for u, v in ARCH if v > 0.290 or u > 3][::-1]
    line = [*over, (0.474, 0.984), (FOOT[0] + 0.002, FOOT[1] + 0.005), *upper[1:], *smooth(behind, 2), *LID_SEAM, *LAMP_TOP[::-1], *LAMP_LOW, *SEAM[::-1], *[p for p in arch if p[0] < 3.118], (2.436, 0.292), *HIND[:-1], (2.712, 1.076)]
    flap = rounded(up_to([(2.910, 0.858), (3.132, 0.852), (3.132, 0.984), (2.910, 0.984)]), 0.026, 0.02)
    panel("fuel flap", "paint", skin, grown(flap, -0.0016), LEFT, roll=0.002, cell=0.0145, mirror=True)
    panel("side", "paint", skin, grown(rounded(line, 0.003, 0.02), -0.0012), LEFT, [flap], deep=0.02, cell=0.0145, mirror=True)
    houses(ARCH, (AXLES, TYRE))


def glass():
    ahead, aft = (0, -1, 0.9), (0, 1, 0.9)
    for name, pane_, way, tint in (("windscreen", screen, ahead, "glass"), ("rear window", back_glass, aft, "dark glass")):
        t = np.linspace(0.004, pane_.long - 0.004, 30)
        wide = pane_.wide(t) - 0.005
        line = rounded([*zip(wide, t), *zip(-wide[::-1], t[::-1])], 0.012, 0.03)
        panel(name + " rubber", "gloss black", pane_, line, way, [grown(line, -0.035 if name == "windscreen" else -0.022)], roll=0.002, deep=0.015, sunk=0.004, cell=0.03, mirror=False)
        panel(name, tint, pane_, grown(line, -0.012), way, roll=0.001, deep=0.003, sunk=0.0055, cell=0.03)
    cowl = lambda uv: np.stack([uv[:, 0], uv[:, 1], 0.976 - 0.02 * (np.abs(uv[:, 0]) / 0.75) ** 2 + 0.10 * (uv[:, 1] - 0.10 - 0.2 * (uv[:, 0] / 0.754) ** 2)], 1)  # noqa: E731
    xs = np.linspace(-0.755, 0.755, 24)
    bow = lambda x, y: y + 0.17 * np.abs(x / 0.767) ** 2.2  # noqa: E731
    panel("cowl", "black plastic", cowl, rounded([*[(x, bow(x, 0.090)) for x in xs], *[(x, bow(x, 0.150)) for x in xs[::-1]]], 0.004, 0.05), (0, 0, 1), cell=0.05)
    for pivot, reach in ((0.50, 0.62), (-0.10, 0.50)):  # the wipers rest on the glass
        lies = screen(np.array([(pivot, 0.030), (pivot - reach * 0.5, 0.060)])) + (0, -0.010, 0.012)
        sweep("wiper", "black plastic", [lies[0], (lies[0] + lies[1]) / 2 + (0, -0.005, 0.008), lies[1]], ring(0.0050, 8), (0, -1, 1))
        blade = screen(np.column_stack([np.linspace(pivot - 0.02, pivot - reach, 12), np.linspace(0.050, 0.075, 12)])) + (0, -0.008, 0.010)
        sweep("wiper blade", "black rubber", blade, [(-0.004, -0.009), (0.004, -0.009), (0.005, 0.005), (-0.005, 0.005)], (0, -0.6, 0.8))
    box("eye behind the glass", "black plastic", (-0.075, 0.955, 1.300), (0.075, 1.09, 1.362), 0.012)


def top():
    s = np.linspace(-1, 1, 31)
    front = [(roof_wide(1.075) * k, 0.951 + 0.132 * abs(k) ** 2.1) for k in s]
    hind = [(roof_wide(2.765) * k, 2.864 - 0.100 * abs(k) ** 2.6) for k in s[::-1]]
    ys = np.linspace(1.12, 2.74, 40)
    line = [*front, *[(float(roof_wide(y)), y) for y in ys], *hind, *[(-float(roof_wide(y)), y) for y in ys[::-1]]]
    panel("roof", "paint", roof, grown(rounded(line, 0.004, 0.03), -0.003), (0, 0, 1), cell=0.028, deep=0.02)
    seam = np.column_stack([roof_wide(ys), ys])
    sweep("roof strip", "black rubber", roof(seam) - (0, 0, 0.0055), [(-0.005, -0.004), (0.005, -0.004), (0.005, 0.004), (-0.005, 0.004)], mirror=True)
    panel("ceiling", "trim light", roof, rounded([(-0.48, 1.05), (0.48, 1.05), (0.46, 2.74), (-0.46, 2.74)], 0.03), (0, 0, -1), sunk=-0.03)
    fin = np.array([(2.580, -0.004), (2.625, 0.006), (2.690, 0.026), (2.735, 0.046), (2.748, 0.048), (2.755, 0.030), (2.758, -0.004)])
    for k in (1, -1):
        keep("aerial", "paint", [(k * 0.018 * (1 - (h + 0.004) / 0.062), y, float(ROOF_MIDDLE(y)) + h) for y, h in fin], [tuple(range(7)) if k < 0 else tuple(range(7))[::-1]])


def outside_parts():
    sill = rounded([(0.452, 0.176), (1.000, 0.178), (1.565, 0.183), (2.100, 0.190), (2.428, 0.192), (2.434, 0.2885), (2.300, 0.2855), (1.665, 0.2755), (0.963, 0.2595), (0.500, 0.2525), (0.437, 0.2525)], [0.01, 0.3, 0.3, 0.3, 0.01, 0.004, *[0.3] * 4, 0.004], 0.03)
    panel("sill", "paint", skin, sill, LEFT, cell=0.02, deep=0.03, mirror=True)
    # Mirrors: painted above, black below and behind.
    t = np.linspace(0, 2 * np.pi, 44, endpoint=False)
    square = lambda c: np.sign(c) * np.abs(c) ** 0.72  # noqa: E731
    middle = np.array([0.962, 0.735, 1.013])
    shell = smooth([(0.0, 0.0), (0.004, 0.36), (0.020, 0.64), (0.052, 0.86), (0.095, 0.97), (0.150, 1.0), (0.168, 0.985)], 2)  # backwards, and how large it is there

    def outline(d, g, out=0.0):
        up = np.sin(t)
        return np.column_stack([middle[0] + 0.22 * d + (0.112 * g + out) * square(np.cos(t)) - 0.016 * up * g, middle[1] + d + 0.10 * (1 - g) * 0 + 0.030 * np.cos(t) * -g, middle[2] + 0.004 * np.cos(t) + (0.072 * g + out) * square(up) * np.where(up < 0, 0.86, 1)])

    keep_ring("mirror", "gloss black", [outline(d, g) for d, g in shell], np.ones(44, bool))
    keep_ring("mirror cap", "paint", [outline(d, g, 0.0030) - (0, 0.003, 0) for d, g in shell[shell[:, 0] < 0.151]], np.sin(t) > -0.55)
    rim = [outline(0.168, g) + (0, back, 0) for g, back in ((0.985, 0), (0.94, -0.003), (0.90, -0.006))]
    keep_ring("mirror rim", "black plastic", rim, np.ones(44, bool), facing=1)
    keep("mirror glass", "mirror", rim[-1] + (0, 0.001, 0), [tuple(range(44))], np.tile((0, 1, 0), (44, 1)), True)
    foot = skin(up_to([(0.770, 0.893)]))[0]
    sweep("mirror arm", "gloss black", [foot + (-0.02, 0.0, -0.012), foot + (0.035, 0.004, 0.012), (middle[0] - 0.035, 0.800, 0.955), (middle[0] - 0.010, 0.810, 0.975)], ring(0.042, 24, 0.42), (0, 1, 0), mirror=True)
    low = int(np.argmin(np.abs(t - (2 * np.pi - 0.42))))  # low on the outer side, from its front to its back
    path = np.array([outline(d, g, 0.0035)[low] for d, g in shell[(shell[:, 0] > 0.025) & (shell[:, 0] < 0.15)]])
    sweep("mirror lamp", "amber", smooth(path, 2), ring(0.0035, 8), (0, 0, 1), mirror=True)


def body():
    for build in (doors, windows, around, glass, top, outside_parts):
        build()
