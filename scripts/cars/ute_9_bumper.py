"""The front bumper of the rounder ute's successor: creased painted faces with a black vent at each corner, below them a black field with the fog lamps, and a
silver beam across. Every corner was worked out from two photographs or more. Corners are (x, y, z) in metres."""
import numpy as np

from facets import FlatFaces
from panels import both, box, circle, grown, keep, panel, rounded, sweep
from ute_8_skin import GAP
from ute_9_lamp import FOOT, INNER_LOW, SEAM
from ute_9_skin import SKIN, corners, fenced, with_faces

FORE, MIDDLE = (0, -1, 0), SKIN.ahead
SNUG = 0.003  # the lamps sit this much closer to the paint than one panel to the next
CORNER = [(-0.334, 0.946), (-0.410, 1.008), SEAM]  # the seam between wing and bumper, from the flare up to the lamp

PAINTED = corners({
    "lamp seam": (0.842, -0.477, 1.076), "lamp foot": (0.824, -0.531, 1.064), "grille top": (0.541, -0.823, 1.044), "shelf in": (0.539, -0.843, 1.025), "shelf": (0.806, -0.592, 1.007), "recess": (0.803, -0.600, 0.972), "rim": (0.632, -0.754, 0.985), "rim bend": (0.587, -0.795, 0.956), "rim side": (0.563, -0.817, 0.908),
    "seam at arch": (0.923, -0.328, 0.951), "edge low": (0.875, -0.511, 0.705), "ridge": (0.853, -0.594, 0.696), "vent top": (0.790, -0.606, 0.947), "vent within": (0.736, -0.640, 0.946), "vent low": (0.822, -0.592, 0.748), "vent tip": (0.632, -0.712, 0.861),
    "grille foot": (0.524, -0.850, 0.857), "ledge middle": (0, -0.924, 0.857), "ledge": (0.280, -0.919, 0.857), "chamfer top": (0.500, -0.914, 0.834), "chamfer middle": (0, -0.978, 0.834), "chamfer": (0.280, -0.968, 0.834), "mouth top": (0.489, -0.911, 0.800), "mouth middle": (0, -0.968, 0.800), "mouth": (0.280, -0.960, 0.800),
    "chamfer low": (0.713, -0.748, 0.624), "mouth low": (0.682, -0.782, 0.610), "chamfer foot": (0.730, -0.685, 0.494), "mouth foot": (0.691, -0.711, 0.495), "arch low": (0.842, -0.528, 0.495), "above middle": (0, -0.902, 1.044), "above": (0.280, -0.894, 1.044), "shelf middle": (0, -0.924, 1.025), "shelf half": (0.280, -0.918, 1.025)})
EDGES = [("shelf middle", "shelf half", "shelf in", "shelf", "ridge"), ("vent low", "recess", "rim", "rim bend", "rim side", "grille foot"), ("rim", "vent within"), ("vent low", "vent tip", "grille foot", "ledge", "ledge middle"), ("chamfer middle", "chamfer", "chamfer top", "chamfer low", "chamfer foot"), ("ridge", "chamfer low"), ("vent low", "ridge"), ("ridge", "edge low")]
AROUND = {  # so that no face ends right at an edge of the bumper
    "below middle": (MIDDLE - 0.02, 0.770, PAINTED["mouth middle"][2]), "below top": (PAINTED["mouth top"][0] - 0.02, 0.770, PAINTED["mouth top"][2]), "below low": (PAINTED["mouth low"][0] - 0.03, 0.590, PAINTED["mouth low"][2]),
    "below foot": (PAINTED["mouth foot"][0] - 0.03, 0.465, PAINTED["mouth foot"][2]), "below arch": (PAINTED["arch low"][0], 0.465, PAINTED["arch low"][2]), "behind edge": (-0.440, 0.690, PAINTED["edge low"][2]), "behind arch": (-0.470, 0.470, PAINTED["arch low"][2]),
    "calm foot": (-0.300, 0.690, 0), "calm arch": (-0.120, 0.930, 0), "calm": (-0.120, 1.060, 0), "calm top": (-0.120, 1.105, 0), "over seam": (-0.440, 1.105, 0), "over lamp": (-0.560, 1.090, 0)}
PAINT = FlatFaces(PAINTED | AROUND, EDGES, SKIN, soft=0.0045)

DARK = corners({
    "mouth top": (0.489, -0.905, 0.800), "inner top": (0.404, -0.906, 0.799), "fold top": (0.486, -0.915, 0.790), "fold low": (0.480, -0.922, 0.630), "inner low": (0.401, -0.922, 0.630), "mouth low": (0.682, -0.778, 0.610), "fog top": (0.655, -0.792, 0.585), "fog foot": (0.655, -0.745, 0.500),
    "fog in": (0.560, -0.840, 0.545), "mouth foot": (0.691, -0.708, 0.495), "beam out": (0.541, -0.866, 0.565), "beam low": (0.549, -0.805, 0.440), "low in": (0.629, -0.698, 0.408), "arch low": (0.846, -0.526, 0.490), "out": (0.866, -0.474, 0.466), "step": (0.799, -0.543, 0.399), "low": (0.560, -0.760, 0.405)})
DARK_EDGES = [("fold top", "fold low"), ("fold low", "beam out"), ("mouth low", "fog top", "fog in"), ("mouth foot", "low in"), ("arch low", "mouth foot"), ("out", "step", "low in")]
BLACK = FlatFaces(fenced(DARK, ["mouth top", "inner top", "inner low", "beam low", "low", "low in", "step", "out", "arch low"]), DARK_EDGES, SKIN)

BEAM = corners({
    "inner": (0.401, -0.926, 0.630), "top": (0.478, -0.926, 0.629), "out": (0.541, -0.878, 0.565), "notch": (0.360, -0.945, 0.601), "notch middle": (0, -0.978, 0.597), "fold": (0.455, -0.942, 0.586), "fold middle": (0, -0.988, 0.586), "out bend": (0.544, -0.862, 0.500), "bend": (0.447, -0.936, 0.507), "bend middle": (0, -0.984, 0.490),
    "low": (0.549, -0.817, 0.440), "foot": (0.440, -0.880, 0.420), "foot middle": (0, -0.930, 0.418)})
BEAM_EDGES = [("top", "fold"), ("fold middle", "fold", "out"), ("fold", "bend"), ("bend middle", "bend", "out bend")]
SILVER = FlatFaces(fenced(BEAM, ["notch", "inner", "top", "out", "out bend", "low", "foot"]) | {"over middle": (MIDDLE - 0.02, 0.640, BEAM["notch middle"][2]), "under middle": (MIDDLE - 0.02, 0.380, BEAM["foot middle"][2])}, BEAM_EDGES, SKIN)

painted, dark, beam = (with_faces(faces).across for faces in (PAINT, BLACK, SILVER))


def wing(uv):
    """The smooth skin of the wing. At the seam it meets the bumper's flat faces exactly, and it comes to rest behind it: faces of its own would cut its round corner off."""
    seam = np.array(CORNER)
    high = np.clip(uv[:, 1], seam[0, 1], seam[-1, 1])
    at = np.column_stack([np.interp(high, seam[:, 1], seam[:, 0]), high])
    behind = np.clip((uv[:, 0] - at[:, 0]) / 0.22, 0, 1)
    return SKIN.wing(uv) + (with_faces(PAINT).side(at) - SKIN.side(at)) * (1 - behind**2 * (3 - 2 * behind))[:, None]


def ahead(points):  # from (u, z) to what across() takes
    return [(u - MIDDLE, z) for u, z in points]


def of(places, names):
    return ahead([places[n][:2] for n in names.split(", ")])


def on_both_sides(faces):
    pairs = [ahead(fold) for fold in faces.folds()]
    return pairs + [[(-u, z) for u, z in pair] for pair in pairs]


VENT = of(PAINTED, "vent top, vent within, vent tip, vent low")


def shell():
    vent = rounded(VENT, [0.006, 0.010, 0.003, 0.004], 0.01)
    low = [(0, 0.8005), *of(PAINTED, "mouth top, mouth low, mouth foot, arch low")]
    arch = ahead([(-0.500, 0.600), (-0.485, 0.680), (-0.440, 0.750), (-0.390, 0.830), (-0.310, 0.940)])  # it ends behind the flare
    up = [*ahead([*CORNER, (FOOT[0], FOOT[1] + SNUG), (-0.80, 1.050 + SNUG)]), (PAINTED["grille top"][0] - MIDDLE, 1.0455 + SNUG), *of(PAINTED, "grille foot")]
    half = [*low[1:], *arch, *up]
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]]], 0.004, 0.02)
    panel("bumper", "paint", painted, grown(line, -GAP), FORE, [vent, vent[::-1] * (-1, 1)], cell=0.010, deep=0.03, folds=on_both_sides(PAINT))
    eye = circle((-0.7865 - MIDDLE, 0.672), 0.0105, 28)
    panel("parking eye gap", "dark", painted, grown(eye, 0.0015), FORE, sunk=-0.0003, deep=0.001, roll=0.0002, mirror=True)
    panel("parking eye", "paint", painted, eye, FORE, sunk=-0.0015, deep=0.003, roll=0.0015, mirror=True)


def vents():
    """A black frame, and within it four flat faces that fall inwards to one place, like an arrow head pressed into the bumper."""
    line = rounded(VENT, [0.006, 0.010, 0.003, 0.004], 0.01)
    panel("vent frame", "gloss black", painted, grown(line, -0.0012), FORE, [grown(line, -0.0075)], roll=0.002, deep=0.03, sunk=0.004, cell=0.012, mirror=True)
    top, within, tip, low = rim = [np.array(p) for p in VENT]
    middle = sum(rim) / 4
    rim = painted(np.array([p + (middle - p) / np.linalg.norm(middle - p) * 0.007 for p in rim])) + (0, 0.008, 0)
    deepest = painted(np.array([0.42 * low + 0.33 * tip + 0.25 * top])) + (-0.012, 0.050, 0)
    for k, stuff in enumerate(("satin black", "satin black", "black plastic", "satin black")):
        keep("vent", stuff, np.array([rim[k], rim[(k + 1) % 4], deepest[0]]), [(0, 1, 2)], None, True)
    for k in (2, 3):  # the two edges that catch the light
        way = np.linspace(rim[k], deepest[0], 8)
        sweep("vent edge", "satin", way + (0, -0.0008, 0), [(-0.0010, -0.001), (0.0010, -0.001), (0.0010, 0.001), (-0.0010, 0.001)], FORE, mirror=True)


FOG = of(DARK, "fog top, fog in") + ahead([(DARK["fog in"][0], 0.498), (DARK["fog foot"][0], 0.503)])


def black_field():
    line = rounded([*of(DARK, "mouth top, inner top, inner low"), *of(BEAM, "top, out"), *of(DARK, "beam low, low, low in, step, out, arch low, mouth foot, mouth low")], [0.004, 0.003, 0.003, *[0.004] * 2, 0.004, 0.006, 0.006, 0.01, 0.004, 0.002, 0.002, 0.006], 0.02)
    fog = rounded(FOG, [0.004, 0.004, 0.006, 0.006], 0.01)
    panel("bumper field", "black plastic", dark, grown(line, -0.001), FORE, [fog], roll=0.002, deep=0.03, sunk=0.002, cell=0.013, mirror=True, folds=[ahead(fold) for fold in BLACK.folds()])
    panel("fog hollow", "gloss black", dark, grown(fog, 0.002), FORE, sunk=0.030, cell=0.03, mirror=True)
    middle = np.array(ahead([(float(SKIN.u_at(0.622)), 0.536)]))[0]
    glass = rounded([middle + p for p in ((-0.027, -0.028), (0.027, -0.028), (0.027, 0.028), (-0.027, 0.028))], 0.012, 0.008)
    panel("fog lamp ring", "satin", dark, glass, FORE, [grown(glass, -0.004)], roll=0.001, deep=0.03, sunk=0.006, cell=0.02, mirror=True)
    panel("fog lamp", "lamp bowl", dark, grown(glass, -0.004), FORE, roll=0.004, deep=0.01, sunk=0.018, cell=0.01, mirror=True)
    panel("fog lamp light", "lens", dark, circle(middle, 0.014, 28), FORE, roll=0.004, deep=0.01, sunk=0.012, cell=0.01, mirror=True)
    panel("fog lamp cover", "clear", dark, grown(glass, -0.0035), FORE, roll=0.002, deep=0.003, sunk=0.007, cell=0.02, mirror=True)


def silver_beam():
    half = [*of(BEAM, "low, out bend, out, top, inner, notch")]
    line = rounded([*half, *[(-a, z) for a, z in half[::-1]], *[(-a, z) for a, z in of(BEAM, "foot")], *of(BEAM, "foot")], 0.004, 0.02)
    panel("bumper beam", "bumper silver", beam, line, FORE, roll=0.003, deep=0.05, cell=0.013, folds=on_both_sides(SILVER))
    under = rounded(both([(0.482, 0.424), (0.474, 0.376), (0.195, 0.373), (0.141, 0.412)]), 0.006, 0.02)
    panel("under the beam", "black plastic", SKIN.nose(0.030), under, FORE, roll=0.004, deep=0.04, cell=0.03)


def lip():
    line = rounded(ahead([(-0.480, 0.462), (-0.572, 0.396), (-0.860, 0.398), (-0.960, 0.350), (-1.060, 0.348), (-1.050, 0.328), (-0.640, 0.332), (-0.500, 0.380)]), 0.008, 0.02)
    panel("bumper lip", "black plastic", SKIN.across, line, FORE, roll=0.004, deep=0.05, sunk=0.006, cell=0.02, mirror=True)


def mouth():
    """Behind the opening: two thin bars, the radar's flat box in the middle, and the bracket that carries the number plate."""
    panel("behind the mouth", "dark", SKIN.nose(0.110), rounded(both([(0.45, 0.815), (0.45, 0.56)]), 0.01), FORE, cell=0.05)

    def across(name, stuff, low, high, z, tall, back):
        x = np.linspace(low, high, 30)
        sweep(name, stuff, SKIN.nose(back)(np.column_stack([x, np.full(30, z)])), [(-0.006, -tall), (0.006, -tall), (0.006, tall), (-0.006, tall)], (0, 0, 1))
    for z in (0.761, 0.725):
        across("mouth bar", "satin black", -0.405, 0.405, z, 0.0018, 0.050)
    for z in np.arange(0.690, 0.790, 0.0125):
        across("cooler", "dark metal", -0.37, 0.37, z, 0.0026, 0.095)
    for x in (-0.31, -0.19, 0.19, 0.31):
        sweep("mouth post", "satin black", SKIN.nose(0.054)(np.array([(x, 0.690), (x, 0.740), (x, 0.795)])), [(-0.0016, -0.006), (0.0016, -0.006), (0.0016, 0.006), (-0.0016, 0.006)], FORE)
    front = float(SKIN.nose()(np.array([(0.0, 0.73)]))[0, 1])
    box("radar", "gloss black", (-0.066, front + 0.030, 0.680), (0.066, front + 0.060, 0.798), 0.006)
    for s in (1, -1):
        wall = rounded([(s * 0.404, 0.798), (s * 0.401, 0.632), (s * 0.398, 0.632), (s * 0.400, 0.798)], 0.0005, 0.02)
        panel("mouth wall", "black plastic", SKIN.nose(0.020), wall, FORE, roll=0.0002, deep=0.09, cell=0.03)
    panel("plate bracket", "black plastic", SKIN.nose(0.020), rounded(both([(0.400, 0.682), (0.392, 0.637), (0.313, 0.635), (0.289, 0.648)]), 0.004, 0.02), FORE, roll=0.003, deep=0.03, cell=0.03)


def number_plate():
    front = -1.000
    box("number plate", "plate", (-0.186, front - 0.006, 0.545), (0.186, front, 0.679), 0.003)
    box("plate holder", "black plastic", (-0.190, front - 0.001, 0.543), (0.190, front + 0.007, 0.684), 0.004)
    box("plate holder", "black plastic", (-0.110, front + 0.004, 0.625), (0.110, front + 0.060, 0.690), 0.004)


def bumper():
    for build in (shell, vents, black_field, silver_beam, lip, mouth, number_plate):
        build()
