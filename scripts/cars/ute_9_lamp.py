"""The slim lamp of the rounder ute's successor. Every edge was traced onto the skin from a photograph from ahead and one from the side. Places are (u, z)."""
import numpy as np

from panels import circle, grown, panel, rounded, sweep
from ute_9_skin import LAMP_TOP, SKIN, wing

FACING = (0.5, -0.8, 0)
SEAM = (-0.495, 1.076)  # here wing, bumper and lamp meet
FOOT, INNER_LOW, INNER_TOP = (-0.560, 1.062), (-1.041, 1.046), (-1.050, 1.119)
REAR = [(-0.387, 1.172), (-0.389, 1.143)]  # beside the wing, downwards


def on_wing(line):  # near its hind tip the wing rolls over already: there the way along the skin is longer than the height
    out = []
    for u, z in line:
        way = np.linspace(z - 0.002, z + 0.080, 400)
        out.append((u, float(np.interp(z, wing(np.column_stack([np.full(400, u), way]))[:, 2], way))))
    return out


def top(u, below=0.0):
    return u, float(np.interp(-u, -np.array(LAMP_TOP)[:, 0], np.array(LAMP_TOP)[:, 1])) - below


def lamp_line():
    upper = [top(u, 0.003) for u in np.linspace(-0.392, INNER_TOP[0], 16)]
    return rounded(on_wing([*upper, INNER_LOW, (-0.80, 1.050), FOOT, SEAM, REAR[1]]), [0.004, *[0.3] * 14, 0.004, 0.006, 0.3, 0.06, 0.1, 0.02], 0.02)


def part(name, stuff, line, radius, sunk, deep=0.03, roll=0.002, holes=()):
    panel(name, stuff, wing, rounded(on_wing(line), radius, 0.015), FACING, holes, roll=roll, deep=deep, sunk=sunk, cell=0.012, mirror=True)


def day_light():
    """The bright band: along the bonnet as far as the bar, and a broad blade at the outer end that turns forwards along the foot."""
    outer, inner = np.linspace(-0.560, -1.022, 12), np.linspace(-1.024, -0.590, 12)
    part("day light", "day light", [*[top(u, 0.009) for u in outer], *[top(u, 0.0235) for u in inner]], [0.003, *[0.0] * 10, 0.002, 0.002, *[0.0] * 10, 0.003], 0.010)
    blade = [(-0.506, 1.155), (-0.549, 1.151), (-0.612, 1.095), (-0.742, 1.082), (-0.768, 1.067), (-0.560, 1.074), (-0.528, 1.080)]
    part("day light", "day light", blade, [0.004, 0.006, 0.010, 0.006, 0.003, 0.03, 0.02], 0.009)


def lamps():
    line = lamp_line()
    panel("lamp edge", "gloss black", wing, grown(line, -0.001), FACING, [grown(line, -0.0055)], roll=0.002, deep=0.05, sunk=0.001, cell=0.02, mirror=True)
    panel("lamp ground", "gloss black", wing, grown(line, -0.005), FACING, sunk=0.055, deep=0.002, cell=0.025, mirror=True)
    panel("lamp cover", "clear", wing, grown(line, -0.0045), FACING, roll=0.001, deep=0.002, sunk=0.003, cell=0.02, mirror=True)
    day_light()
    # Behind the blade the indicator: fine lamellae, one over the other.
    part("indicator bowl", "lamp bowl", [(-0.402, 1.160), (-0.404, 1.143), (-0.505, 1.082), (-0.500, 1.150)], 0.004, 0.030, 0.02, 0.004)
    for z in np.arange(1.088, 1.152, 0.0075):
        ends = np.interp(z, [1.080, 1.143, 1.160], [-0.490, -0.412, -0.410]), -0.500
        along = np.linspace(*ends, 8)
        sweep("indicator lamella", "white lamp", wing(np.array(on_wing([(u, z) for u in along]))) - np.array(FACING) * 0.012, [(-0.010, -0.0013), (0.010, -0.0013), (0.010, 0.0013), (-0.010, 0.0013)], (0, 0, 1), mirror=True)
    # Within the band three dark chambers with a lens each.
    part("lamp bowl", "lamp within", [(-0.628, 1.116), top(-0.640, 0.026), top(-1.022, 0.026), (-1.022, 1.054), (-0.780, 1.060), (-0.750, 1.086), (-0.640, 1.099)], 0.004, 0.036, 0.02, 0.004)
    for u, z, size in ((-0.700, 1.109, 0.0135), (-0.835, 1.086, 0.0195), (-0.945, 1.080, 0.0185)):
        ring = circle((u, z), size, 36)
        for name, stuff, shape, sunk, deep, roll, holes in (("lens frame", "chrome", ring, 0.024, 0.02, 0.0012, [grown(ring, -0.0024)]), ("lamp lens", "lens", grown(ring, -0.0022), 0.025, 0.02, 0.006, ()), ("lamp lens light", "lit lamp", grown(ring, -size * 0.45), 0.022, 0.004, 0.002, ())):
            panel(name, stuff, SKIN.side, shape, FACING, holes, roll=roll, deep=deep, sunk=sunk, cell=0.012, mirror=True)
    for a, b in (((-0.768, 1.112), (-0.790, 1.062)), ((-0.892, 1.106), (-0.905, 1.056))):  # bright walls between them
        sweep("lamp wall", "chrome", SKIN.side(np.array([a, b])) - np.array(FACING) * 0.020, [(-0.0012, -0.012), (0.0012, -0.012), (0.0012, 0.012), (-0.0012, 0.012)], FACING, mirror=True)
