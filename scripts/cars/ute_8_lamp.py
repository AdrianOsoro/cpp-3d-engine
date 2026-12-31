"""The rounder ute's front lamp. Every edge was traced from three photographs onto the skin; they agreed to within half a
centimetre. All places are (u, z) on the skin: the body narrows upwards, so an edge given in (x, z) would lean."""
import numpy as np

from panels import circle, grown, panel, rounded, sweep
from ute_8_skin import WING_TOP, side

FACING = (0.5, -0.8, 0)
INNER = -1.000, -0.938  # where it meets the frame of the grille, above and below
SEAM = (-0.420, 0.958)  # here wing, bumper and lamp meet
REAR = [(-0.284, 1.115), (-0.297, 1.087), (-0.333, 1.042), (-0.373, 0.999), SEAM]  # beside the wing, downwards
BELOW = [(-0.465, 0.947), (-0.527, 0.941), (-0.595, 0.940), (-0.900, 0.936)]  # above the bumper, forwards

ROD = [(-0.900, 1.026), (-0.712, 1.037), (-0.712, 1.018), (-0.892, 1.004)]  # the light across it


def top(u, below):
    return u, float(WING_TOP(u)) - below


def lamp_line():
    upper = [top(u, 0.002) for u in np.linspace(-0.290, INNER[0], 16)]
    return rounded([*upper, (INNER[1], 0.933), *BELOW[::-1], *REAR[::-1]], [0.012, *[0.3] * 14, 0.004, 0.006, 0.05, 0.1, 0.1, 0.1, 0.05, 0.1, 0.1, 0.1, 0.03], 0.02)


def part(name, stuff, line, radius, sunk, deep=0.03, roll=0.002, holes=()):
    panel(name, stuff, side, rounded(line, radius, 0.015), FACING, holes, roll=roll, deep=deep, sunk=sunk, cell=0.012, mirror=True)


def day_light():
    """The bright band: along the bonnet, down beside the grille and back again, as far as the foot."""
    outer, inner = np.linspace(-0.324, -0.956, 14), np.linspace(-0.912, -0.330, 14)
    band = [*[top(u, 0.0115) for u in outer], (-0.963, 1.038), (-0.921, 0.974), (-0.884, 0.964), (-0.641, 0.967), (-0.650, 0.980), (-0.871, 0.978), (-0.893, 0.989), (-0.922, 1.034), *[top(u, 0.0245) for u in inner]]
    part("day light", "day light", band, [0.004, *[0.0] * 12, 0.008, 0.012, 0.02, 0.02, 0.003, 0.003, 0.015, 0.015, 0.008, 0.004, *[0.0] * 12, 0.004], 0.012)


def lamps():
    line = lamp_line()
    panel("lamp edge", "gloss black", side, grown(line, -0.001), FACING, [grown(line, -0.007)], roll=0.0025, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", side, grown(line, -0.005), FACING, sunk=0.055, deep=0.002, cell=0.025, mirror=True)
    panel("lamp cover", "clear", side, grown(line, -0.006), FACING, roll=0.001, deep=0.002, sunk=0.003, cell=0.02, mirror=True)
    day_light()
    foot = [(-0.645, 0.979), (-0.508, 0.986), (-0.458, 0.991), (-0.411, 0.966), (-0.425, 0.956), (-0.466, 0.947), (-0.535, 0.944), (-0.594, 0.945), (-0.618, 0.960), (-0.636, 0.967)]
    part("lamp foot", "lamp silver", foot, [0.003, 0.05, 0.01, 0.005, 0.01, 0.03, 0.03, 0.02, 0.01, 0.003], 0.011)
    # Within the band all is dark, so that the lights stand out: a rod of light, the round one it runs to, a bright fin beside that, and the indicator behind.
    bowl = [(-0.906, 1.029), (-0.877, 0.986), (-0.661, 0.987), (-0.553, 0.992), *[top(u, 0.029) for u in np.linspace(-0.545, -0.898, 8)]]
    part("lamp bowl", "lamp within", bowl, [0.004, 0.015, 0.05, 0.004, 0.004, *[0.0] * 6, 0.004], 0.040, 0.02, 0.004)
    part("lamp roof", "lamp bowl", [(-0.880, 1.041), (-0.715, 1.050), (-0.640, 1.066), *[top(u, 0.031) for u in (-0.640, -0.720, -0.800, -0.872)]], 0.003, 0.034, 0.01, 0.003)
    part("lamp rod frame", "chrome", ROD, 0.004, 0.027, 0.02, 0.003)
    part("lamp rod", "lit lamp", grown(np.array(ROD), -0.0040), 0.003, 0.0235, 0.004, 0.0015)
    part("lamp rod end", "chrome", [(-0.903, 1.030), (-0.870, 1.031), (-0.879, 1.017), (-0.866, 1.004), (-0.893, 1.002)], 0.002, 0.022, 0.01, 0.002)
    ledge = np.array([(-0.880, 0.993), (-0.846, 0.997), (-0.832, 1.009), (-0.752, 1.007), (-0.738, 0.996), (-0.668, 0.995)])
    sweep("lamp ledge", "chrome", side(ledge) - np.array(FACING) * 0.030, [(-0.0010, -0.002), (0.0010, -0.002), (0.0010, 0.0014), (-0.0010, 0.0014)], FACING, mirror=True)
    ring = circle((-0.684, 1.029), 0.0265, 40)
    part("lens frame", "chrome", ring, 0.0, 0.019, holes=[grown(ring, -0.0032)], roll=0.0014)
    part("lamp lens", "lens", grown(ring, -0.0030), 0.0, 0.020, 0.02, 0.008)
    part("lamp lens light", "lit lamp", circle((-0.684, 1.029), 0.0125, 24), 0.0, 0.0165, 0.004, 0.003)
    fin = [(-0.620, 1.062), (-0.593, 1.068), (-0.571, 1.063), (-0.577, 1.036), (-0.590, 1.010), (-0.607, 0.991), (-0.622, 0.992), (-0.612, 1.024)]
    part("lamp fin", "chrome", fin, [0.008, 0.012, 0.006, 0.03, 0.03, 0.004, 0.004, 0.04], 0.010, 0.03, 0.006)
    within = [(-0.606, 1.055), (-0.590, 1.057), (-0.590, 1.034), (-0.600, 1.016), (-0.605, 1.026)]
    part("lamp fin's hollow", "lamp within", within, 0.003, 0.0085, 0.003, 0.001)
    part("lamp post", "white lamp", [(-0.533, 1.072), (-0.545, 1.026), (-0.544, 1.004), (-0.526, 0.995), (-0.512, 0.995), (-0.521, 1.026), (-0.508, 1.074)], [0.006, 0.03, 0.01, 0.01, 0.004, 0.03, 0.006], 0.012, 0.03, 0.004)
    turn = [(-0.481, 1.002), (-0.453, 1.004), (-0.389, 1.034), (-0.347, 1.068), (-0.324, 1.099), top(-0.372, 0.032), top(-0.500, 0.032)]
    part("indicator bowl", "lamp within", turn, [0.006, 0.02, 0.05, 0.03, 0.006, 0.05, 0.006], 0.032, 0.02, 0.005)
    part("indicator mirror", "lamp bowl", [(-0.485, 1.030), (-0.420, 1.043), (-0.372, 1.075), top(-0.385, 0.036), top(-0.495, 0.036)], 0.006, 0.026, 0.01, 0.004)
