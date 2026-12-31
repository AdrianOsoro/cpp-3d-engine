"""What hangs behind and below the tray of the 70 series' ute: lamps on steel brackets, the spare wheel lying in its cradle, the number plate to one side, and the hitch.
Measured on photographs of an Australian car."""
import numpy as np

from bumpers import tow_hitch
from panels import box, panel, ring, rounded, sweep, turned
from s70_body import TYRE, WIDE as TYRE_WIDE
from tub import bent
from tyres import all_terrain, tyre
from wheels import RIM, hung

HIND = (0, 1, 0)
LAMP = [(0.535, 0.602, "white lamp"), (0.602, 0.745, "red lamp"), (0.745, 0.868, "amber")]  # from the middle outwards


def rear(back, under):
    """`back`: y of the tray's end; `under`: the height of its underside."""
    lamps(back, under)
    spare(back)
    plate(back)
    tow_hitch(back + 0.030, 0.560, 0.56)
    box("hitch arm", "black plastic", (0.375, 3.90, 0.530), (0.425, back - 0.46, 0.660), 0.006, True)
    box("hitch arm", "black plastic", (0.375, back - 0.56, 0.530), (0.425, back - 0.43, 0.620), 0.006, True)


def lamps(back, under):
    low, high, face = under - 0.115, under - 0.014, back + 0.004
    box("lamp back", "zinc", (0.522, face - 0.040, low - 0.008), (0.884, face - 0.034, under), 0.001, True)
    box("lamp shelf", "zinc", (0.505, back - 0.110, low - 0.016), (0.892, back + 0.010, low - 0.012), 0.001, True)
    box("lamp shelf's lip", "zinc", (0.505, back + 0.006, low - 0.040), (0.892, back + 0.010, low - 0.012), 0.001, True)
    box("lamp post", "zinc", (0.495, back - 0.030, low - 0.040), (0.499, back + 0.008, under), 0.001, True)
    cheek = rounded([(back + 0.010, under), (back - 0.215, under), (back - 0.110, low - 0.040), (back + 0.010, low - 0.040)], 0.004)
    for out in (1, -1):
        panel("lamp cheek", "zinc", lambda uv, out=out: np.stack([np.full(len(uv), 0.890 + 0.002 * out), uv[:, 0], uv[:, 1]], 1), cheek, (out, 0, 0), roll=0.001, deep=0.001, mirror=True)
    for a, b, stuff in LAMP:
        box("rear lamp", stuff, (a + 0.0004, face - 0.036, low), (b - 0.0004, face, high), 0.004, True)
        if stuff == "red lamp":
            a += 0.052  # its inner part is a flat reflector
        for x in np.arange(a + 0.009, b - 0.006, 0.0075):  # pressed into the glass: a grid of small prisms
            sweep("lamp grid", stuff, [(x, face, low + 0.007), (x, face, high - 0.007)], [(-0.0030, -0.0006), (0.0030, -0.0006), (0.0, 0.0016)], HIND, mirror=True)
        for z in np.arange(low + 0.010, high - 0.006, 0.0075):
            sweep("lamp grid", stuff, [(a + 0.006, face, z), (b - 0.006, face, z)], [(-0.0030, -0.0006), (0.0030, -0.0006), (0.0, 0.0016)], HIND, mirror=True)
    for x in (0.568, 0.808):
        for z in (low + 0.010, high - 0.010):
            turned("lamp screw", "chrome", (x, face, z), HIND, [(0, 0.0048), (0.0025, 0.0044), (0.0034, 0.0)], 14, True)
    box("small reflector", "reflector red", (0.665, back + 0.007, under + 0.052), (0.735, back + 0.014, under + 0.073), 0.002, True)


def spare(back):
    """It lies flat under the tray's end."""
    hung((0, back - TYRE - 0.030, 0.755), lambda: tyre(np.zeros(3), 1, TYRE, TYRE_WIDE, RIM, all_terrain), lying=True)
    y = back - 0.026
    for x in (0.330,):
        turned("cradle post", "zinc", (x, y, 0.590), (0, 0, 1), [(0, 0.0095), (0.325, 0.0095)], 14, True)
    box("cradle", "zinc", (-0.500, y - 0.018, 0.572), (0.500, y + 0.018, 0.598), 0.003)
    box("cradle end", "zinc", (0.480, y - 0.022, 0.560), (0.504, y + 0.016, 0.775), 0.003, True)
    turned("cradle bolt", "chrome", (0.504, y, 0.590), (1, 0, 0), [(0, 0.010), (0.007, 0.0095), (0.008, 0.0)], 6, True)


def plate(back):
    middle, y = 0.665, back - 0.050
    box("plate holder", "black plastic", (middle - 0.150, y - 0.030, 0.660), (middle + 0.150, y - 0.018, 0.735), 0.004)
    box("rear plate", "gloss black", (middle - 0.186, y - 0.016, 0.528), (middle + 0.186, y - 0.008, 0.662), 0.002)
    for x in (middle - 0.11, middle + 0.11):
        turned("plate lamp", "white lamp", (x, y - 0.004, 0.722), (0, 0, -1), [(0, 0.017), (0.010, 0.016), (0.018, 0.010), (0.020, 0.0)], 20)
        turned("plate lamp's cap", "chrome", (x, y - 0.004, 0.720), (0, 0, 1), [(0, 0.019), (0.006, 0.019), (0.012, 0.012), (0.013, 0.0)], 20)


def exhaust():
    """Along the car's left, over the axle, and out beside the wheel."""
    box("exhaust box", "dark metal", (0.45, 1.95, 0.50), (0.62, 2.55, 0.62), 0.05)
    line = bent([(0.53, 2.50, 0.56), (0.53, 2.75, 0.62), (0.545, 3.20, 0.86), (0.530, 3.62, 0.80), (0.555, 3.86, 0.63), (0.600, 4.00, 0.555), (0.640, 4.09, 0.490)], 80, 8)
    sweep("exhaust", "exhaust steel", line, ring(0.029, 18), (0, 0, 1))
    way = line[-1] - line[-3]
    turned("tail pipe", "exhaust steel", line[-1], way / np.linalg.norm(way), [(-0.01, 0.0290), (0.030, 0.0315), (0.030, 0.0290), (-0.004, 0.0270)], 28)
    turned("tail pipe within", "soot", line[-1], way / np.linalg.norm(way), [(0.001, 0.0272), (0.001, 0.0)], 28)
