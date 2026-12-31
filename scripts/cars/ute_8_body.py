"""The rounder ute behind its nose: doors, windscreen, roof, the cab's back, mirrors and steps."""
import numpy as np

from cabin import window
from panels import box, grown, keep, loft, panel, ring, rounded, sweep, turned
from s70_skin import table
from ute_8_nose import DOOR, LEFT
from ute_8_skin import GAP, ROOF_RIM, ROOF_ROLL, rim, roof, screen, side

TOP = [(0.462, 1.362), (0.700, 1.505), (0.900, 1.612), (1.100, 1.684), (1.300, 1.719), (1.530, 1.733)]  # the front door's upper edge
BACK = [(1.900, 1.736), (2.180, 1.730), (2.335, 1.698), (2.415, 1.600), (2.438, 1.450), (2.412, 1.200), (2.385, 0.950), (2.342, 0.740), (2.265, 0.585), (2.150, 0.525)]  # the rear one's upper and hind edge
BETWEEN = [(1.540, 0.525), (1.482, 0.950), (1.495, 1.285), (1.530, 1.733)]
FRONT_GLASS = rounded([(0.640, 1.322), (0.800, 1.462), (0.960, 1.560), (1.120, 1.628), (1.300, 1.668), (1.462, 1.682), (1.428, 1.287), (0.900, 1.264), (0.700, 1.270)], [0.02, 0.4, 0.4, 0.4, 0.4, 0.022, 0.022, 0.3, 0.05])
REAR_GLASS = rounded([(1.602, 1.686), (1.900, 1.690), (2.130, 1.684), (2.250, 1.640), (2.288, 1.510), (2.250, 1.400), (2.175, 1.318), (1.900, 1.302), (1.560, 1.290)], [0.022, 0.5, 0.2, 0.08, 0.12, 0.15, 0.04, 0.5, 0.022])


def doors():
    front = rounded([*DOOR, *TOP, *BETWEEN[2::-1], (0.560, 0.505)], [0.02, 0.3, 0.5, 0.3, 0.05, 0.05, *[0.4] * 4, 0.01, 0.3, 0.4, 0.012, 0.03])
    rear = rounded([*BETWEEN, *BACK], [0.012, 0.4, 0.3, 0.01, 0.5, 0.3, 0.12, 0.12, 0.4, 0.6, 0.6, 0.35, 0.12, 0.10])
    for name, line, hole in (("front door", front, FRONT_GLASS), ("rear door", rear, REAR_GLASS)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], cell=0.022, mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass", frame=0.012)
    # The post between the windows is black.
    for line in ([(1.4305, 1.300), (1.4925, 1.300), (1.5255, 1.715), (1.463, 1.690)], [(1.4985, 1.300), (1.564, 1.300), (1.601, 1.690), (1.5325, 1.715)]):
        panel("black post", "gloss black", side, rounded(line, 0.006), LEFT, roll=0.002, deep=0.004, sunk=-0.0012, cell=0.03, mirror=True)
    panel("rear window bar", "black rubber", side, rounded([(2.090, 1.310), (2.112, 1.311), (2.182, 1.678), (2.160, 1.682)], 0.004), LEFT, roll=0.002, sunk=0.004, mirror=True)
    corner = rounded([(0.500, 1.330), (0.632, 1.402), (0.652, 1.318), (0.690, 1.272), (0.500, 1.290)], 0.014)
    panel("mirror foot", "black plastic", side, corner, LEFT, roll=0.003, deep=0.006, sunk=-0.0015, mirror=True)
    belt = np.array([(0.70, 1.262), (0.90, 1.257), (1.43, 1.280), (1.56, 1.283), (1.90, 1.295), (2.18, 1.311)])
    ys = np.linspace(0.70, 2.18, 40)
    sweep("belt", "chrome", side(np.column_stack([ys, np.interp(ys, *belt.T)])) + (0.001, 0, 0), [(-0.005, -0.004), (0.005, -0.004), (0.005, 0.004), (-0.005, 0.004)], LEFT, mirror=True)
    for y, z in ((1.300, 1.140), (2.172, 1.165)):
        hollow = rounded([(y - 0.075, z - 0.030), (y + 0.080, z - 0.030), (y + 0.080, z + 0.030), (y - 0.075, z + 0.030)], 0.028)
        panel("handle hollow", "black plastic", side, hollow, LEFT, roll=0.004, sunk=0.002, deep=0.01, mirror=True)
        at = side(np.array([(y, z)]))[0]
        t = np.linspace(-1, 1, 24)
        path = np.stack([np.full(24, at[0] - 0.018) + 0.052 * (1 - np.abs(t) ** 5), y + 0.132 * t, np.full(24, z)], 1)
        sweep("handle", "chrome", path, ring(0.0225, 20, 0.6), LEFT, mirror=True)
    turned("lock", "chrome", side(np.array([(1.215, 1.140)]))[0], LEFT, [(0, 0.011), (0.003, 0.011), (0.004, 0.009), (0.004, 0)], 20, True)


def windscreen():
    t = np.linspace(0, 1, 14)
    edge = rim(t)
    whole = np.array([*zip(edge, t), *zip(-edge[::-1], t[::-1])])
    line = rounded(whole, [0.03, *[1.0] * 12, 0.05, 0.05, *[1.0] * 12, 0.03], 0.05)
    ahead = (0, -1, 0.9)
    panel("screen rubber", "black rubber", screen, grown(line, -0.002), ahead, [grown(line, -0.020)], roll=0.004, deep=0.02, sunk=0.002, cell=0.06)
    panel("screen pane", "glass", screen, grown(line, -0.016), ahead, roll=0.001, deep=0.003, sunk=0.004, cell=0.05)
    # The posts beside it, from the wing up into the roof's edge.
    fold = ROOF_RIM + ROOF_ROLL * 1.15
    up, back = np.linspace(0, 1, 22), np.linspace(0.87, 2.33, 36)
    bend, wide = np.linspace(0, np.pi / 2, 14), fold - 0.012
    turn = np.concatenate([np.column_stack([wide - 0.06 + 0.06 * np.cos(bend), 2.37 + 0.06 * np.sin(bend)]), np.column_stack([np.linspace(wide - 0.08, wide - 0.26, 10), np.full(10, 2.43)])])  # round the cab's hind corner
    inner = np.concatenate([screen(np.column_stack([rim(up) + 0.001, up])), roof(np.column_stack([np.full(36, fold - 0.012), back])), roof(turn)])
    door = table([DOOR[-1], *TOP, *BACK[:3]], 0.02)
    y = np.concatenate([np.linspace(0.426, 0.955, 22), np.linspace(0.975, 2.30, 36)])
    outer = side(np.column_stack([y, door(y) + GAP]))
    outer = np.concatenate([outer, hind_corner(np.column_stack([np.linspace(2.335, 2.75, 24), np.linspace(1.706, CORNER, 24)]))])
    loft("front post", "paint", outer, inner, 0.010, (0.8, -0.4, 0.5))
    foot = side(np.array([(0.426, 1.324)] * 4)) + np.array([(0, 0, 0), (-0.01, -0.02, -0.004), (-0.02, -0.06, -0.012), (-0.03, -0.11, -0.022)])
    loft("post's foot", "paint", foot, screen(np.array([(0.753, 0.0), (0.745, 0.002), (0.735, 0.003), (0.725, 0.004)])) + np.array([(0, 0, 0), (0, -0.02, 0), (0, -0.05, -0.008), (0, -0.09, -0.02)]), 0.004, (0.4, -0.3, 0.8))
    cowl = lambda uv: np.stack([uv[:, 0], uv[:, 1], 1.268 + 0.012 * (np.abs(uv[:, 0]) / 0.75) ** 2 + 0.10 * (uv[:, 1] - 0.05 - 0.235 * (uv[:, 0] / 0.754) ** 2)], 1)  # noqa: E731
    xs = np.linspace(-0.74, 0.74, 24)
    bow = lambda x, y: y + 0.230 * (x / 0.754) ** 2  # noqa: E731
    panel("cowl", "black plastic", cowl, rounded([*[(x, bow(x, 0.005)) for x in xs], *[(x, bow(x, 0.155)) for x in xs[::-1]]], 0.01, 0.05), (0, 0, 1), cell=0.05)
    for pivot in (0.46, -0.14):  # the wipers rest on the glass
        lies = screen(np.array([(pivot, 0.02), (pivot - 0.30, 0.070), (pivot - 0.02, 0.045), (pivot - 0.56, 0.085)])) + (0, -0.010, 0.013)
        sweep("wiper", "black plastic", [lies[0], (lies[0] + lies[1]) / 2 + (0, -0.006, 0.008), lies[1]], ring(0.0055, 8), (0, -1, 1))
        blade = screen(np.column_stack([np.linspace(pivot - 0.02, pivot - 0.58, 12), np.linspace(0.045, 0.085, 12)])) + (0, -0.010, 0.012)
        sweep("wiper blade", "black rubber", blade, [(-0.004, -0.011), (0.004, -0.011), (0.005, 0.006), (-0.005, 0.006)], (0, -0.6, 0.8))
    box("eye behind the glass", "black plastic", (-0.075, 0.765, 1.610), (0.075, 0.90, 1.680), 0.015)


def top():
    fold = ROOF_RIM + ROOF_ROLL * 1.15
    lead = [(x, float(screen(np.array([(min(abs(x), 0.664), 1.0)]))[0, 1])) for x in np.linspace(-0.655, 0.655, 24)]
    line = rounded([*lead, (fold, 0.90), (fold, 2.432), (-fold, 2.432), (-fold, 0.90)], [0.02, *[0.4] * 22, 0.02, 0.03, 0.07, 0.07, 0.03], 0.04)
    panel("roof", "paint", roof, grown(line, -0.001), (0, 0, 1), cell=0.03)
    ys = np.linspace(0.98, 2.40, 40)
    ditch = roof(np.column_stack([np.full(40, fold - 0.008), ys]))
    sweep("roof strip", "black rubber", ditch - (0.001, 0, 0.004), [(-0.007, -0.004), (0.007, -0.004), (0.007, 0.004), (-0.007, 0.004)], mirror=True)
    panel("ceiling", "trim light", roof, rounded([(-0.60, 0.92), (0.60, 0.92), (0.60, 2.40), (-0.60, 2.40)], 0.03), (0, 0, -1), sunk=-0.03)
    fin = np.array([(2.10, 0.0), (2.13, 0.010), (2.20, 0.034), (2.255, 0.060), (2.27, 0.060), (2.275, 0.0)])
    for k in (1, -1):
        keep("aerial", "gloss black", [(k * 0.016 * (1 - z / 0.075), y, 1.803 + z) for y, z in fin], [tuple(range(6)) if k < 0 else tuple(range(6))[::-1]])


CAB, ROUND, CORNER = 2.500, 0.055, 1.722  # where the cab ends, how round its hind corners are, and how high they reach


def hind_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    ends = CAB - 0.030 * np.clip((z - 1.25) / 0.5, 0, 1) - ROUND
    turn = np.clip((u - ends) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - ends - ROUND * np.pi / 2, 0)
    at = side(np.column_stack([np.minimum(u, ends), z]))
    return np.stack([at[:, 0] - ROUND * (1 - np.cos(turn)) - beyond, np.where(turn > 0, ends + ROUND * np.sin(turn), u), z], 1)


def cab_back():
    line = rounded([*BACK[3:], (2.150, 0.450), (2.505, 0.450), (2.565, 0.60), (2.565, 1.20), (2.545, CORNER - 0.004), (2.338, 1.699)], [0.12, 0.4, 0.6, 0.6, 0.35, 0.12, 0.10, 0.02, 0.04, 0.02, 0.2, 0.02, 0.01])
    panel("cab corner", "paint", hind_corner, grown(line, -GAP), LEFT, cell=0.018, mirror=True)
    wall = lambda uv: np.stack([uv[:, 0], CAB - 0.030 * np.clip((uv[:, 1] - 1.25) / 0.5, 0, 1) + 0.0005, uv[:, 1]], 1)  # noqa: E731
    hole = rounded([(-0.700, 1.365), (0.700, 1.365), (0.590, 1.680), (-0.590, 1.680)], 0.05)
    panel("cab back", "paint", wall, rounded([(-0.80, 0.60), (0.80, 0.60), (0.775, 1.30), (0.605, 1.735), (-0.605, 1.735), (-0.775, 1.30)], 0.02), (0, 1, 0), [hole])
    window("back window", wall, hole, (0, 1, 0), clear="dark glass")
    xs = np.linspace(-0.45, 0.45, 20)
    loft("roof's hind edge", "paint", wall(np.column_stack([xs, np.full(20, 1.728)])), roof(np.column_stack([xs, np.full(20, 2.430)])), 0.006, (0, 1, 0.5))
    # Dark behind all gaps, and what one sees of the doors from within.
    shell = rounded([(0.44, 0.52), (2.13, 0.52), (2.30, 0.72), (2.40, 1.10), (2.41, 1.58), (2.31, 1.69), (2.15, 1.715), (1.53, 1.715), (1.10, 1.665), (0.90, 1.595), (0.44, 1.31)], 0.03)
    holes = [grown(FRONT_GLASS, -0.010), grown(REAR_GLASS, -0.010)]
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.030, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.034, mirror=True)


def outside_parts():
    sill = lambda uv: side(uv) - (0.004, 0, 0)  # noqa: E731
    panel("sill", "paint", sill, rounded([(0.430, 0.445), (2.150, 0.445), (2.150, 0.5195), (0.530, 0.4995), (0.430, 0.4995)], 0.004), LEFT, cell=0.03, mirror=True)
    step = np.array([(0.78, 0.372), (0.930, 0.376), (0.946, 0.390), (0.948, 0.418), (0.936, 0.432), (0.78, 0.442)])
    for a, b in ((0.56, 2.44),):  # the running board, its ends drawn in
        ys = np.array([a - 0.10, a - 0.02, a + 0.10, *np.linspace(a + 0.2, b - 0.2, 8), b - 0.10, b + 0.02, b + 0.10])
        drawn = np.interp(ys, [a - 0.10, a + 0.12, b - 0.12, b + 0.10], [0.130, 0, 0, 0.130])
        many, few = len(ys), len(step)
        places = np.stack([np.maximum(step[None, :, 0] - drawn[:, None], 0.79), np.repeat(ys[:, None], few, 1), np.repeat(step[None, :, 1], many, 0)], 2).reshape(-1, 3)
        faces = [(i * few + k, i * few + (k + 1) % few, (i + 1) * few + (k + 1) % few, (i + 1) * few + k) for i in range(many - 1) for k in range(few)]
        keep("step", "black plastic", places, [f[::-1] for f in faces], None, True)
    for y in np.linspace(0.72, 2.28, 14):
        box("step grip", "black rubber", (0.825, y - 0.042, 0.428), (0.918, y + 0.042, 0.4395), 0.003, True)
    # Mirrors: a bright cap ahead, black behind and below.
    shell = np.array([(0.0, 0.0), (0.012, 0.5), (0.04, 0.80), (0.085, 0.96), (0.125, 1.0)])  # backwards, and how large it is there
    t = np.linspace(0, 2 * np.pi, 40, endpoint=False)
    square = lambda c: np.sign(c) * np.abs(c) ** 0.55  # noqa: E731
    middle = np.array([0.990, 0.565, 1.390])
    for name, stuff, part in (("mirror cap", "chrome", np.sin(t) > -0.30), ("mirror", "gloss black", None)):
        ringed = [np.column_stack([middle[0] + 0.112 * g * square(np.cos(t)) * (1 - 0.10 * np.sin(t)) + 0.10 * d, np.full(40, middle[1] + d), middle[2] + 0.090 * g * square(np.sin(t))]) for d, g in shell]
        if part is not None:
            keep_ring(name, stuff, [r + (r - middle) * (0.018, 0, 0.018) - (0, 0.002, 0) for r in ringed[:4]], part)
        else:
            keep_ring(name, stuff, ringed, np.ones(40, bool))
    glass = [np.column_stack([middle[0] + 0.0125 + 0.112 * g * square(np.cos(t)) * (1 - 0.10 * np.sin(t)), np.full(40, middle[1] + d), middle[2] + 0.090 * g * square(np.sin(t))]) for d, g in ((0.125, 1.0), (0.121, 0.96), (0.118, 0.90))]
    keep_ring("mirror rim", "black plastic", glass, np.ones(40, bool), facing=1)
    plate = np.column_stack([glass[2][:, 0], np.full(40, middle[1] + 0.119), glass[2][:, 2]])
    keep("mirror glass", "mirror", plate, [tuple(range(40))], np.tile((0, 1, 0), (40, 1)), True)
    sweep("mirror arm", "black plastic", [(0.800, 0.585, 1.312), (0.860, 0.600, 1.314), (0.930, 0.615, 1.322)], ring(0.036, 20, 0.70), (0, 1, 0), mirror=True)
    box("mirror lamp", "amber", (1.078, 0.585, 1.360), (1.1085, 0.640, 1.371), 0.005, True)
    panel("flap", "black rubber", lambda uv: np.stack([uv[:, 0], 0.500 + 0.10 * (uv[:, 1] - 0.4), uv[:, 1]], 1), rounded([(0.66, 0.24), (0.915, 0.24), (0.905, 0.52), (0.66, 0.56)], 0.02), (0, -1, 0), deep=0.012, mirror=True)
    panel("flap behind", "black rubber", lambda uv: np.stack([uv[:, 0], 0.508 + 0.10 * (uv[:, 1] - 0.4), uv[:, 1]], 1), rounded([(0.66, 0.24), (0.915, 0.24), (0.905, 0.52), (0.66, 0.56)], 0.02), (0, 1, 0), deep=0.004, mirror=True)


def keep_ring(name, stuff, rings, part, facing=-1):
    many, places = len(rings[0]), np.concatenate(rings)
    faces = []
    for i in range(len(rings) - 1):
        for k in range(many):
            if part[k] and part[(k + 1) % many]:
                f = (i * many + k, i * many + (k + 1) % many, (i + 1) * many + (k + 1) % many, (i + 1) * many + k)
                faces.append(f if facing < 0 else f[::-1])
    middle = places.mean(0)
    p = places
    good = []
    for f in faces:
        n = np.cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]) + np.cross(p[f[2]] - p[f[0]], p[f[3]] - p[f[0]])
        away = p[list(f)].mean(0) - (middle + (0, 0.05, 0))
        good.append(f if (n @ away) * -facing > 0 else f[::-1])
    keep(name, stuff, places, good, None, True)


def body():
    for build in (doors, windscreen, top, cab_back, outside_parts):
        build()
