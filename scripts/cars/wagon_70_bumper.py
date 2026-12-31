"""The rear bumper of the 70 series' wagon and what is under it: black ends that reach round to the wheels, bright parts with the indicators, a step between two
uprights, the tow hitch with its pin, and the end of the exhaust. Every measure was read in photographs from behind and from the car's left hind corner."""
import numpy as np

from panels import box, circle, grown, keep, outside, panel, ring, rounded, sweep, turned
from pictures import field, lay, pictured, sheet, step

LAST = 3.874  # y of its hind face
UNDER, OVER = 0.479, 0.620  # heights of the bright parts
HINDWARDS, UP = (0, 1, 0), (0, 0, 1)
EDGE = 0.014  # how round the bright parts' upper edge is
PLATE = 3.788  # y of the plate in the middle
LINE = np.array([(0.842, 3.215), (0.848, 3.32), (0.843, 3.62), (0.830, 3.735), (0.789, 3.825), (0.715, LAST - 0.007), (0.60, LAST), (0.300, LAST)])  # its outer side from above


def outer_line():
    dense = np.concatenate([[p + (q - p) * k / 6 for k in range(6)] for p, q in zip(LINE, LINE[1:])] + [[LINE[-1]]])
    for _ in range(7):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    return dense


HIND = outer_line()[::-1]  # x grows
hind = lambda x: np.interp(np.abs(x), HIND[:, 0], HIND[:, 1])  # noqa: E731


def bright(uv):  # (x, up along the face, round its upper edge and forward along its top)
    x, s = uv[:, 0], uv[:, 1]
    face = OVER - EDGE - UNDER
    turn = np.clip((s - face) / EDGE, 0, np.pi / 2)
    beyond = np.maximum(s - face - EDGE * np.pi / 2, 0)
    return np.column_stack([x, hind(x) - EDGE * (1 - np.cos(turn)) - beyond, np.where(turn > 0, OVER - EDGE + EDGE * np.sin(turn), UNDER + s)])


def ends():
    path = outer_line()
    path = path[path[:, 0] > 0.700]
    # Its section, from below: a rounded foot, an upright face, and a broad round shoulder.
    section = rounded([(-0.150, 0.466), (-0.012, 0.466), (0.0, 0.505), (0.001, 0.590), (-0.004, 0.655), (-0.150, 0.664)], [0, 0.018, 0.03, 0.05, 0.030, 0], 0.006)
    way = np.gradient(path, axis=0)
    out = np.column_stack([way[:, 1], -way[:, 0]]) / np.linalg.norm(way, axis=1)[:, None]
    high = np.interp(path[:, 1], [3.2, 3.77, 3.815, 3.850, LAST], [1.0, 1.0, 0.955, 0.875, 0.840])  # behind the lamp its shoulder comes down to the bright parts
    foot = np.interp(path[:, 1], [3.2, 3.55, LAST], [0.0, 0.004, 0.012])
    many, rows = len(section), []
    for place, o, h, f in zip(path, out, high, foot):
        rows.append(np.column_stack([place + o * section[:, :1], 0.466 + f + (section[:, 1] - 0.466) * (h - f / 0.2)]))
    places = np.concatenate(rows)
    faces = [(i * many + j, i * many + (j + 1) % many, (i + 1) * many + (j + 1) % many, (i + 1) * many + j) for i in range(len(rows) - 1) for j in range(many)]
    keep("rear bumper end", "black plastic", places, outside(places, [*faces, tuple(range(many))[::-1], tuple((len(rows) - 1) * many + j for j in range(many))]), None, True)
    # A drop-shaped bulge that carries the round reflector.
    look = np.array([0.36, 0.93, 0]) / np.hypot(0.36, 0.93)
    spot, tip = np.array([0.7690, 3.8600, 0.5495]), np.array([0.8060, 3.7650, 0.5520])
    aside, t = np.cross(look, UP), np.linspace(0, 2 * np.pi, 48, endpoint=False)
    rings = []
    for part in np.linspace(1, 0, 12):
        radius = 0.0370 * (1 - part ** 1.7) + 0.0002
        rings.append(spot + (tip - spot) * part + radius * (np.cos(t)[:, None] * aside + np.sin(t)[:, None] * np.array(UP)))
    faces = [(i * 48 + j, i * 48 + (j + 1) % 48, (i + 1) * 48 + (j + 1) % 48, (i + 1) * 48 + j) for i in range(11) for j in range(48)]
    places = np.concatenate(rings)
    keep("reflector bulge", "black plastic", places, outside(places, [*faces, tuple(range(48))[::-1], tuple(11 * 48 + j for j in range(48))]), None, True)
    turned("reflector rim", "black rubber", spot, look, [(-0.004, 0.0368), (0.0018, 0.0364), (0.0030, 0.0350), (0.0030, 0.0335), (0.0010, 0.0325)], 64, True)
    turned("reflector", "reflector red", spot, look, [(0.0008, 0.0322), (0.0026, 0.0312), (0.0036, 0.0270), (0.0040, 0.0)], 64, True)


def lamp_picture(low, high):
    """Amber on the outside, red within, both over ribs in a dark box."""
    size = (high[0] - low[0], high[1] - low[1])
    colours, x, z = sheet(size, 4000)
    x, z = x + low[0], z + low[1]
    lay(colours, step(x, 0.5850, 0.001), (0.50, 0.080, 0.001))
    lay(colours, 1 - step(x, 0.5850, 0.001), (0.17, 0.0008, 0.002))
    warm = field(x, z, (0.592, low[1] + 0.012), (0.660, high[1] - 0.006), 0.006)
    lay(colours, warm, (0.86, 0.175, 0.002))
    lay(colours, 0.55 * warm * np.exp(-((x - 0.632) / 0.022) ** 2 - ((z - 0.540) / 0.018) ** 2), (1.0, 0.27, 0.003))
    net = np.maximum(np.abs((x / 0.0036) % 1 - 0.5), 0.8 * np.abs((z / 0.0044) % 1 - 0.5)) * 2
    lay(colours, warm * np.clip((net - 0.62) * 1.4, 0, 0.42), (0.28, 0.040, 0.001))
    red = field(x, z, (0.5015, low[1] + 0.011), (0.5770, high[1] - 0.006), 0.006)
    lay(colours, red, (0.66, 0.0015, 0.006))
    lay(colours, 0.40 * red * step(-x, -0.525, 0.030), (0.36, 0.0005, 0.003))
    lay(colours, 0.14 * red * (0.5 + 0.5 * np.cos(x * 2 * np.pi / 0.0040)), (0.10, 0.0, 0.001))
    dots = (np.abs((x / 0.0050) % 1 - 0.5) < 0.17) & (np.abs((z / 0.0045) % 1 - 0.5) < 0.17)
    lay(colours, 0.7 * dots * field(x, z, (0.532, 0.541), (0.545, 0.556), 0.002), (0.85, 0.03, 0.14))
    lay(colours, 0.85 * np.exp(-((x - 0.5850) / 0.0040) ** 2), (0.045, 0.002, 0.001))
    for away in (x - low[0], high[0] - x, z - low[1], high[1] - z):
        lay(colours, 0.60 * np.exp(-(away / 0.0035) ** 2), (0.05, 0.003, 0.001))
    pictured("bumper lamp picture", colours, 0.05)


def bright_parts():
    s = lambda z: z - UNDER  # noqa: E731
    top = float(OVER - EDGE - UNDER + EDGE * np.pi / 2) + 0.066
    frame = rounded([(0.457, 0.4985), (0.706, 0.5000), (0.7095, 0.6035), (0.457, 0.6025)], [0.013, 0.013, 0.013, 0.013], 0.008)
    # The lamp's frame reaches to its outer edge, so that it goes round the frame on three sides.
    line = rounded([(0.330, 0.0), (0.694, 0.004), (0.7005, s(0.4980)), (0.4545, s(0.4965)), (0.4545, s(0.6050)), (0.7125, s(0.6060)), (0.7060, top), (0.330, top)], [0.004, 0.006, 0.003, 0.013, 0.013, 0.003, 0.006, 0.004], 0.015)
    around = OVER - EDGE - UNDER + np.linspace(0, EDGE * np.pi / 2, 6)
    panel("bright bumper", "chrome", bright, line, HINDWARDS, roll=0.002, deep=0.012, cell=0.016, creases=tuple(around), mirror=True)
    flat = lambda xz: np.column_stack([xz[:, 0], hind(xz[:, 0]), xz[:, 1]])  # noqa: E731
    hole = rounded([(0.4860, 0.5080), (0.6765, 0.5095), (0.6830, 0.5905), (0.4860, 0.5870)], 0.005, 0.008)
    panel("bumper lamp frame", "satin black", flat, frame, HINDWARDS, [hole], roll=0.0045, deep=0.016, sunk=-0.0050, cell=0.012, mirror=True)
    panel("bumper lamp wall", "satin black", flat, grown(hole, 0.0015), HINDWARDS, [grown(hole, -0.0018)], roll=0.0004, deep=0.018, sunk=0.0000, mirror=True)
    low, high = hole.min(0), hole.max(0)
    lamp_picture(low, high)
    panel("bumper lamp", "bumper lamp picture", flat, grown(hole, -0.0012), HINDWARDS, roll=0.0030, deep=0.010, sunk=0.0045, cell=0.015, mirror=True, onto=lambda xz: (xz - low) / (high - low))
    for x, z in ((0.6580, 0.5510), (0.5045, 0.5480)):
        turned("bumper lamp screw", "chrome", (x, LAST - 0.0042, z), HINDWARDS, [(-0.002, 0.0043), (0.0018, 0.0041), (0.0032, 0.0026), (0.0036, 0.0)], 20, True)
    for side, xs in ((1, (0.400, 0.612)), (-1, (0.400, 0.612))):
        for x in xs:
            turned("bumper top bolt", "alloy", (side * x, 3.822, OVER), UP, [(-0.002, 0.0125), (0.0015, 0.0120), (0.0050, 0.0085), (0.0062, 0.0)], 24)
    box("behind the bright bumper", "dark", (0.332, 3.810, 0.484), (0.690, 3.852, 0.612), 0.004, True)


def middle():
    """Two bent straps, between them a plate with holes and a step of aluminium."""
    path = np.array([(3.722, 0.6280), (3.800, 0.6275), (3.8450, 0.6265), (3.8740, 0.6200), (3.8885, 0.6030), (3.8930, 0.5800), (3.8925, 0.5400), (3.8850, 0.5050), (3.8740, 0.4800)])
    dense = np.concatenate([[p + (q - p) * k / 5 for k in range(5)] for p, q in zip(path, path[1:])] + [[path[-1]]])
    for _ in range(5):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    strap = rounded([(-0.0170, -0.030), (0.0170, -0.030), (0.0170, 0.0), (-0.0170, 0.0)], [0.002, 0.002, 0.0065, 0.0065], 0.0018)
    outwards = np.gradient(dense, axis=0)
    outwards = np.column_stack([np.zeros(len(dense)), -outwards[:, 1], outwards[:, 0]])
    for x in (0.3140, -0.3140):
        sweep("bumper strap", "satin black", np.column_stack([np.full(len(dense), x), dense]), strap, outwards)
    web = lambda yz: np.column_stack([np.full(len(yz), 0.301), yz])  # noqa: E731
    panel("bumper web", "black plastic", web, rounded([(PLATE - 0.01, 0.482), (3.868, 0.482), (3.882, 0.545), (3.880, 0.600), (3.866, 0.616), (PLATE - 0.01, 0.620)], 0.006), (-1, 0, 0), roll=0.001, deep=0.02, mirror=True)
    holes = [circle((side * x, z), size, 28) for side in (1, -1) for x, z, size in ((0.271, 0.5610, 0.0170), (0.1725, 0.5630, 0.0165), (0.1370, 0.5640, 0.0085), (0.0435, 0.5790, 0.0066), (0.0435, 0.5345, 0.0066))]
    plate = lambda xz: np.column_stack([xz[:, 0], PLATE - 0.10 * np.maximum(xz[:, 1] - 0.604, 0) ** 0.5 * 1.0, xz[:, 1]])  # noqa: E731
    panel("bumper plate", "satin black", plate, rounded([(-0.302, 0.485), (0.302, 0.485), (0.302, 0.6225), (-0.302, 0.6225)], 0.004), HINDWARDS, holes, roll=0.0016, deep=0.006, cell=0.03, creases=(0.606, 0.612))
    box("behind the plate", "dark", (-0.30, 3.700, 0.485), (0.30, 3.762, 0.600), 0.004)
    # The step, from below: its lip, two fine grooves, and its tread that rises to the plate.
    section = rounded([(3.846, 0.4805), (3.8765, 0.4805), (3.8790, 0.5080), (3.8740, 0.5165), (3.8560, 0.5185), (3.8550, 0.5170), (3.8525, 0.5170), (3.8515, 0.5190), (3.8340, 0.5205), (3.8330, 0.5190), (3.8305, 0.5190), (3.8295, 0.5210), (PLATE, 0.5245), (PLATE, 0.5130), (3.846, 0.5080)], [0.001, 0.003, 0.004, 0.004, 0.0004, 0.0004, 0.0004, 0.0004, 0.0004, 0.0004, 0.0004, 0.0004, 0, 0, 0.004], 0.0025)
    sweep("back step", "bright alloy", [(-0.2865, 0, 0), (0, 0, 0), (0.2865, 0, 0)], section * (-1, 1))
    box("bumper deck", "satin black", (-0.735, 3.655, 0.602), (0.735, 3.800, 0.6180), 0.005)
    box("under the bumper", "black plastic", (-0.695, 3.700, 0.394), (0.695, 3.806, 0.482), 0.010)
    for side in (1, -1):
        for x in (0.420, 0.560):
            turned("valance bolt", "satin", (side * x, 3.806, 0.462), HINDWARDS, [(0, 0.0065), (0.004, 0.0062), (0.0045, 0.0)], 6)


def hitch():
    """The square tube of the tow bar with its cap, the cheeks that carry it, and the pin with its spring clip."""
    cheek = rounded([(3.600, 0.440), (3.600, 0.292), (3.632, 0.279), (3.652, 0.268), (3.726, 0.284), (3.762, 0.308), (3.835, 0.308), (3.840, 0.392), (3.828, 0.430), (3.740, 0.440)], [0.01, 0.02, 0.012, 0.012, 0.02, 0.012, 0.006, 0.012, 0.012, 0.01])
    slot = rounded([(3.640, 0.301), (3.662, 0.304), (3.662, 0.318), (3.640, 0.316)], 0.003)
    for side in (1, -1):
        skin = lambda yz, side=side: np.column_stack([np.full(len(yz), side * 0.0475), yz])
        panel("hitch cheek", "satin black", skin, cheek, (side, 0, 0), [slot], roll=0.0015, deep=0.008)
    box("tow hitch", "satin black", (-0.0405, 3.560, 0.312), (0.0405, 3.846, 0.412), 0.007)
    strap = np.array([(3.700, 0.452), (3.760, 0.448), (3.810, 0.436), (3.842, 0.414), (3.850, 0.396)])
    sweep("hitch strap", "satin black", np.column_stack([np.zeros(5), strap]), rounded([(-0.0435, -0.006), (0.0435, -0.006), (0.0435, 0.0), (-0.0435, 0.0)], 0.002, 0.002), [(0, 0.2, 1), (0, 0.3, 1), (0, 0.5, 1), (0, 1, 0.6), (0, 1, 0.2)])
    box("tow hitch cap", "black rubber", (-0.0400, 3.842, 0.322), (0.0400, 3.858, 0.402), 0.010)
    sweep("tow pin", "chrome", [(-0.070, 3.742, 0.356), (0.066, 3.742, 0.356)], ring(0.0078, 20), UP)
    turned("tow pin head", "chrome", (0.066, 3.742, 0.356), (1, 0, 0), [(-0.004, 0.0098), (0.002, 0.0098), (0.0045, 0.0070), (0.0055, 0.0)], 28)
    wire = np.array([(3.734, 0.318), (3.7395, 0.350), (3.7420, 0.380), (3.7450, 0.405), (3.7550, 0.421), (3.7680, 0.419), (3.7720, 0.405), (3.7640, 0.392), (3.7510, 0.384), (3.7480, 0.370), (3.7520, 0.356), (3.7480, 0.342), (3.7540, 0.322)])
    dense = np.concatenate([[p + (q - p) * k / 5 for k in range(5)] for p, q in zip(wire, wire[1:])] + [[wire[-1]]])
    for _ in range(4):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    sweep("tow pin clip", "chrome", np.column_stack([np.full(len(dense), 0.0605), dense]), ring(0.0017, 8), (1, 0, 0))


def exhaust():
    """A plain steel pipe, browned by heat, cut off aslant and open."""
    knots = np.array([(0.530, 2.05, 0.560), (0.530, 2.35, 0.640), (0.500, 2.75, 0.750), (0.545, 3.15, 0.640), (0.625, 3.42, 0.500), (0.672, 3.62, 0.446), (0.686, 3.74, 0.424), (0.692, 3.845, 0.409)])
    path = np.concatenate([[p + (q - p) * k / 10 for k in range(10)] for p, q in zip(knots, knots[1:])] + [[knots[-1]]])
    for _ in range(30):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    way = np.gradient(path, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    aside = np.cross(way, UP)
    aside /= np.linalg.norm(aside, axis=1)[:, None]
    up = np.cross(aside, way)
    t, many = np.linspace(0, 2 * np.pi, 40, endpoint=False), len(path)
    aslant = np.zeros((many, 40))
    aslant[-6:] = np.linspace(0, 1, 6)[:, None] * 0.020 * np.sin(t)[None]  # its upper edge reaches further back

    def wall(radius, first, back=0.0):
        rows = range(first, many)
        places = np.concatenate([path[i] + radius * (np.cos(t)[:, None] * aside[i] + np.sin(t)[:, None] * up[i]) + way[i] * (aslant[i] - back)[:, None] for i in rows])
        return places, [(i * 40 + j, i * 40 + (j + 1) % 40, (i + 1) * 40 + (j + 1) % 40, (i + 1) * 40 + j) for i in range(len(rows) - 1) for j in range(40)]
    places, faces = wall(0.0300, 0)
    out = np.concatenate([np.cos(t)[:, None] * aside[i] + np.sin(t)[:, None] * up[i] for i in range(many)])
    a, b, c = (places[faces[0][k]] for k in range(3))
    turn = 1 if np.cross(b - a, c - a) @ out[faces[0][0]] > 0 else -1
    keep("exhaust", "exhaust steel", places, [f[::turn] for f in faces], out)
    within, inside_faces = wall(0.0282, many - 20)
    keep("within the exhaust", "soot", within, [f[::-turn] for f in inside_faces], -out[-len(within):])
    edge = np.concatenate([places[-40:], within[-40:]])
    keep("exhaust lip", "bright alloy", edge, [(j, (j + 1) % 40, 40 + (j + 1) % 40, 40 + j)[::turn] for j in range(40)], np.tile(way[-1], (80, 1)))
    turned("exhaust stop", "soot", path[-20], way[-1], [(0, 0.0290), (0.0005, 0.0)], 24)


def bumper():
    for build in (ends, bright_parts, middle, hitch):
        build()
