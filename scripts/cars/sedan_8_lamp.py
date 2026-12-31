"""The sedan's front lamp. Every edge within it was traced from a photograph onto the skin, as was the outline of the whole (LAMP). All places are (u, v) on the skin."""
import numpy as np

from panels import grown, panel, ring, rounded, sweep, turned
from sedan_8_skin import skin

FACING = (0.6, -0.8, 0)
LAMP = [(-1.035, 0.628), (-1.017, 0.653), (-0.973, 0.688), (-0.927, 0.723), (-0.886, 0.758), (-0.862, 0.779), (-0.766, 0.791), (-0.682, 0.799), (-0.598, 0.802), (-0.526, 0.803), (-0.436, 0.808), (-0.347, 0.811), (-0.312, 0.806), (-0.311, 0.790), (-0.359, 0.750), (-0.404, 0.720), (-0.486, 0.703), (-0.612, 0.684), (-0.763, 0.665), (-0.917, 0.644), (-1.015, 0.627)]


def part(name, stuff, line, radius, sunk, deep=0.03, roll=0.002, holes=()):
    panel(name, stuff, skin, rounded(line, radius, 0.012), FACING, holes, roll=roll, deep=deep, sunk=sunk, cell=0.012, mirror=True)


def housing():
    line = rounded(LAMP, [0.006, *[0.3] * 4, 0.012, *[0.3] * 5, 0.05, 0.012, 0.012, 0.3, 0.03, *[0.3] * 4, 0.006], 0.012)
    panel("lamp edge", "gloss black", skin, grown(line, -0.001), FACING, [grown(line, -0.007)], roll=0.0025, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", skin, grown(line, -0.004), FACING, sunk=0.050, deep=0.052, cell=0.025, mirror=True)
    panel("lamp cover", "clear", skin, grown(line, -0.006), FACING, roll=0.001, deep=0.002, sunk=0.003, cell=0.018, mirror=True)


def hooks():
    """The day light: three hooks one within the next, each from the lamp's inner edge outwards and then up. Under them lies the indicator, dark until it blinks."""
    for line in ([(-1.006, 0.6755), (-0.987, 0.689), (-0.928, 0.702), (-0.870, 0.708), (-0.823, 0.721), (-0.787, 0.745), (-0.757, 0.770), (-0.734, 0.771), (-0.764, 0.744), (-0.805, 0.714), (-0.855, 0.697), (-0.906, 0.689), (-0.960, 0.681)],
                 [(-0.972, 0.703), (-0.945, 0.7165), (-0.890, 0.725), (-0.847, 0.743), (-0.818, 0.7635), (-0.798, 0.7635), (-0.828, 0.739), (-0.869, 0.717), (-0.922, 0.706)],
                 [(-0.938, 0.726), (-0.911, 0.740), (-0.876, 0.757), (-0.856, 0.757), (-0.878, 0.741), (-0.910, 0.730)]):
        part("day light", "day light", [(u + 0.020, v) for u, v in line], [0.002, *[0.05] * (len(line) - 1)], 0.018, roll=0.0012)
    band = [(-1.020, 0.638), (-1.000, 0.6585), (-0.946, 0.670), (-0.854, 0.687), (-0.817, 0.698), (-0.763, 0.732), (-0.712, 0.772), (-0.698, 0.772), (-0.747, 0.729), (-0.792, 0.689), (-0.840, 0.671), (-0.920, 0.655)]
    part("indicator", "smoky", band, [0.003, 0.006, *[0.05] * 3, 0.1, 0.002, 0.002, 0.1, 0.04, 0.1, 0.1], 0.014, roll=0.0025)


def projector():
    """One round lens for both beams, in a bright shell that runs out beside it."""
    shell = [(-0.690, 0.777), (-0.750, 0.724), (-0.788, 0.688), (-0.677, 0.694), (-0.598, 0.706), (-0.555, 0.735), (-0.548, 0.768), (-0.565, 0.786)]
    part("lamp shell", "lamp bowl", shell, [0.004, 0.1, 0.006, 0.1, 0.06, 0.05, 0.05, 0.01], 0.034, roll=0.004)
    for s in (1, -1):
        at, way = skin(np.array([(-0.648, 0.736)]))[0] * (s, 1, 1), np.array([s * 0.36, -0.93, 0.03])
        turned("lens ring", "chrome", at - way * 0.042, way, [(-0.02, 0.0415), (0.016, 0.0415), (0.0185, 0.0400), (0.016, 0.0380), (0.004, 0.0370)], 60)
        turned("lamp lens", "lens", at - way * 0.042, way, [(0.004, 0.0372), (0.012, 0.0330), (0.018, 0.0250), (0.022, 0.0140), (0.0235, 0.0)], 48)


def corner():
    """What lies round the corner of the car: a clear box with fine upright ribs, and a dark bar across it."""
    box = [(-0.530, 0.782), (-0.538, 0.745), (-0.548, 0.712), (-0.484, 0.717), (-0.420, 0.730), (-0.388, 0.750), (-0.345, 0.792), (-0.440, 0.794)]
    part("corner box", "lamp bowl", box, [0.004, 0.05, 0.006, 0.05, 0.03, 0.03, 0.004, 0.1], 0.026, roll=0.003)
    for k in range(13):
        u = -0.535 + 0.0125 * k
        low, high = np.interp(u, (-0.548, -0.484, -0.420, -0.385), (0.717, 0.722, 0.736, 0.757)), 0.790
        sweep("lamp rib", "chrome", skin(np.linspace((u, low), (u + 0.004, high), 5)) + np.array([-0.8, 0.6, 0]) * 0.022, ring(0.0022, 6), mirror=True)
    part("corner bar", "gloss black", [(-0.545, 0.752), (-0.548, 0.744), (-0.470, 0.752), (-0.415, 0.764), (-0.470, 0.760)], [0.002, 0.002, 0.1, 0.002, 0.1], 0.014, roll=0.0015)


def lamps():
    housing()
    hooks()
    projector()
    corner()
