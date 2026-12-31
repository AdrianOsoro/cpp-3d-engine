"""The rounder ute's front lamp. Every edge was traced from two photographs, taken from the car's side and from ahead of it, onto the skin; they agreed to within a
centimetre. All places are (u, z) on the skin: the body narrows upwards, so an edge given in (x, z) would lean."""
import numpy as np

from panels import grown, panel, rounded
from ute_8_skin import WING_TOP, side, u_at

FACING = (0.5, -0.8, 0)
INNER = float(u_at(0.484)), float(u_at(0.548))  # where it meets the frame of the grille, above and below
SEAM = (-0.487, 0.979)  # here wing, bumper and lamp meet
REAR = [(-0.347, 1.122), (-0.365, 1.086), (-0.415, 1.033), (-0.468, 0.990), SEAM]  # beside the wing, downwards
BELOW = [(-0.528, 0.967), (-0.600, 0.956), (-0.700, 0.953), (-1.020, 0.953)]  # above the bumper, forwards


def top(u, below):
    return u, float(WING_TOP(u)) - below


def lamp_line():
    upper = [top(u, 0.002) for u in np.linspace(-0.352, INNER[0], 16)]
    return rounded([*upper, (INNER[1], 0.966), *BELOW[::-1], *REAR[::-1]], [0.012, *[0.3] * 14, 0.004, 0.006, 0.05, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.03], 0.02)


def part(name, stuff, line, radius, sunk, deep=0.03, roll=0.002, holes=()):
    panel(name, stuff, side, rounded(line, radius, 0.015), FACING, holes, roll=roll, deep=deep, sunk=sunk, cell=0.012, mirror=True)


def day_light():
    """The bright band: along the bonnet, down beside the grille and back again, as far as the foot."""
    outer, inner = np.linspace(-0.395, -1.092, 14), np.linspace(-1.052, -0.400, 14)
    band = [*[top(u, 0.0115) for u in outer], (-1.106, 1.056), (-1.062, 0.992), (-1.020, 0.982), (-0.747, 0.985), (-0.758, 0.998), (-1.005, 0.996), (-1.030, 1.007), (-1.064, 1.052), *[top(u, 0.0245) for u in inner]]
    part("day light", "day light", band, [0.004, *[0.0] * 12, 0.008, 0.012, 0.02, 0.02, 0.003, 0.003, 0.015, 0.015, 0.008, 0.004, *[0.0] * 12, 0.004], 0.012)


def lamps():
    line = lamp_line()
    panel("lamp edge", "gloss black", side, grown(line, -0.001), FACING, [grown(line, -0.007)], roll=0.0025, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", side, grown(line, -0.005), FACING, sunk=0.055, deep=0.002, cell=0.025, mirror=True)
    panel("lamp cover", "clear", side, grown(line, -0.006), FACING, roll=0.001, deep=0.002, sunk=0.003, cell=0.02, mirror=True)
    day_light()
    foot = [(-0.752, 0.997), (-0.605, 1.004), (-0.551, 1.009), (-0.496, 0.984), (-0.512, 0.974), (-0.560, 0.965), (-0.630, 0.962), (-0.695, 0.963), (-0.722, 0.978), (-0.742, 0.985)]
    part("lamp foot", "chrome", foot, [0.003, 0.05, 0.01, 0.005, 0.01, 0.03, 0.03, 0.02, 0.01, 0.003], 0.011)
    # Within the band: a bright bowl with a rod across it, two square lenses, a clear post, and the indicator behind.
    bowl = [(-1.045, 1.047), (-1.012, 1.004), (-0.770, 1.005), (-0.650, 1.010), *[top(u, 0.029) for u in np.linspace(-0.640, -1.036, 8)]]
    part("lamp bowl", "lamp bowl", bowl, [0.004, 0.015, 0.05, 0.004, 0.004, *[0.0] * 6, 0.004], 0.040, 0.02, 0.004)
    part("lamp rod", "chrome", [(-1.034, 1.043), (-0.822, 1.054), (-0.822, 1.036), (-1.027, 1.019)], 0.003, 0.026, 0.02, 0.004)
    first = [(-0.803, 1.075), (-0.815, 1.040), (-0.803, 1.024), (-0.782, 1.020), (-0.757, 1.020), (-0.744, 1.034), (-0.735, 1.080)]
    second = [(-0.715, 1.068), (-0.694, 1.085), (-0.654, 1.086), (-0.660, 1.070), (-0.686, 1.030), (-0.708, 1.014), (-0.736, 1.016), (-0.724, 1.046)]
    for shape, radii in ((first, [0.006, 0.01, 0.01, 0.01, 0.01, 0.01, 0.006]), (second, [0.01, 0.01, 0.004, 0.01, 0.02, 0.008, 0.004, 0.02])):
        frame = rounded(shape, radii, 0.012)
        part("lens frame", "chrome", frame, 0.0, 0.016, holes=[grown(frame, -0.0035)], roll=0.0015)
        part("lamp lens", "lens", grown(frame, -0.0035), 0.0, 0.015, 0.02, 0.005)
    part("lamp post", "white lamp", [(-0.628, 1.090), (-0.641, 1.044), (-0.640, 1.022), (-0.622, 1.013), (-0.597, 1.013), (-0.602, 1.044), (-0.586, 1.094)], [0.006, 0.03, 0.01, 0.01, 0.004, 0.03, 0.006], 0.012, 0.03, 0.004)
    turn = [(-0.578, 1.020), (-0.545, 1.022), (-0.470, 1.052), (-0.420, 1.086), (-0.394, 1.117), top(-0.450, 0.032), top(-0.570, 0.032)]
    part("indicator bowl", "lamp bowl", turn, [0.006, 0.02, 0.05, 0.03, 0.006, 0.05, 0.006], 0.032, 0.02, 0.005)
