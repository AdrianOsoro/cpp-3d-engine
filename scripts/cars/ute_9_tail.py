"""The tail lamps of the rounder ute's successor: black glass round the corner that reaches forwards along its top, in it a red light shaped like a C, a clear
window with prisms, a dark reflector at the foot and red ribs along the side. Measured in three photographs from behind, solved together."""
import numpy as np

from panels import grown, panel, rounded, sweep
from ute_9_tub import GATE, side, u_behind

FACING = (0.5, 0.8, 0)
INNER = GATE + 0.0035  # where they end beside the tailgate
SIDE_EDGE = [(4.172, 0.913), (4.130, 0.936), (4.088, 1.000), (4.045, 1.090), (4.005, 1.178), (3.902, 1.223), (3.894, 1.274)]  # (u, z), from the foot up to the tip


def behind(points):  # (x, z), as seen from behind, to places on the skin
    return [(float(u_behind(x)), z) for x, z in points]


OUTLINE = [*behind([(INNER, 0.875), (0.772, 0.885), (0.816, 0.897)]), *SIDE_EDGE, *behind([(INNER, 1.271)])]
ROUND = [0.004, 0.2, 0.05, 0.03, 0.03, 0.2, 0.2, 0.02, 0.012, 0.010, 0.004]

WINDOW = rounded(behind([(0.768, 1.221), (0.810, 1.222), (0.811, 1.062), (0.800, 1.014), (0.742, 0.978), (0.742, 1.004), (0.766, 1.045)]), [0.003, 0.003, 0.1, 0.01, 0.003, 0.003, 0.01], 0.008)


def lights():
    """The C: a bar along the top, and a hook that stands upright and runs in along the foot."""
    bar = rounded(behind([(0.743, 1.251), (0.849, 1.256), (0.849, 1.233), (0.743, 1.234)]), 0.003, 0.008)
    hook = rounded(behind([(0.849, 1.223), (0.817, 1.223), (0.816, 1.060), (0.811, 1.003), (0.798, 0.988), (0.743, 0.966), (0.743, 0.936), (0.828, 0.957), (0.843, 0.972), (0.848, 1.060)]), [0.003, 0.003, 0.1, 0.02, 0.02, 0.003, 0.003, 0.02, 0.02, 0.1], 0.008)
    for light in (bar, hook):
        panel("tail light", "reflector red", side, light, FACING, roll=0.0035, deep=0.010, sunk=-0.0045, cell=0.010, mirror=True)
    foot = rounded(behind([(0.743, 0.931), (0.826, 0.951), (0.842, 0.945), (0.842, 0.928), (0.800, 0.908), (0.741, 0.896)]), [0.003, 0.02, 0.01, 0.01, 0.03, 0.003], 0.008)
    panel("tail reflector", "dark red lamp", side, foot, FACING, roll=0.0015, deep=0.004, sunk=-0.0036, cell=0.010, mirror=True)


def window():
    """Clear glass over a bright bowl: a square lamp above, then the indicator's amber prisms, and below a slanting step the one that lights when reversing."""
    panel("tail lamp window", "lamp bowl", side, grown(WINDOW, 0.001), FACING, roll=0.003, deep=0.01, sunk=0.016, cell=0.010, mirror=True)
    ends = lambda z: (np.interp(z, (1.004, 1.045, 1.221), (0.744, 0.768, 0.770)), np.interp(z, (1.014, 1.062, 1.222), (0.799, 0.809, 0.808)))  # noqa: E731
    for z in np.arange(1.052, 1.180, 0.0078):
        near, far = ends(z)
        if z < 1.088:  # above the slanting step
            near = max(near, float(np.interp(z, (1.045, 1.088), (0.766, 0.811))))
        if far - near < 0.008:
            continue
        u = [u for u, _ in behind([(x, z) for x in np.linspace(near, far, 8)])]
        sweep("tail lamp prism", "amber" if 1.085 < z < 1.155 and round(z / 0.0078) % 2 else "frosted", side(np.column_stack([u, np.full(8, z)])), [(-0.014, -0.0036), (-0.014, 0.0036), (-0.0095, 0.0)], FACING, mirror=True)
    square = rounded(behind([(0.773, 1.188), (0.806, 1.189), (0.806, 1.217), (0.773, 1.216)]), 0.003, 0.006)
    panel("tail lamp square", "frosted", side, square, FACING, roll=0.006, deep=0.008, sunk=0.009, cell=0.008, mirror=True)
    low = rounded(behind([(0.744, 1.002), (0.768, 1.041), (0.809, 1.082), (0.809, 1.062), (0.799, 1.016), (0.744, 0.981)]), 0.002, 0.008)
    panel("reversing lamp", "frosted", side, low, FACING, roll=0.004, deep=0.008, sunk=0.006, cell=0.008, mirror=True)
    panel("tail lamp cover", "clear", side, grown(WINDOW, 0.0005), FACING, roll=0.001, deep=0.002, sunk=-0.0025, cell=0.02, mirror=True)


def ribs():
    """Along the side, where the black glass has a red field with fine ribs across."""
    edge = [(3.940, 1.254), (3.955, 1.226), (4.072, 1.186), (4.092, 1.120), (4.110, 1.060), (4.126, 0.990)]
    last = float(u_behind(0.853))
    field = rounded([*edge, (last, 0.980), (last, 1.254)], [0.004, 0.012, 0.010, 0.1, 0.1, 0.004, 0.003, 0.003], 0.01)
    panel("tail lamp field", "dark red lamp", side, field, FACING, roll=0.001, deep=0.003, sunk=-0.0034, cell=0.012, mirror=True)
    for z in np.arange(0.996, 1.248, 0.0115):
        fore = float(np.interp(z, [p[1] for p in edge[::-1]], [p[0] for p in edge[::-1]])) + 0.004
        us = np.linspace(fore, last - 0.003, 10)
        sweep("tail lamp rib", "red lamp", side(np.column_stack([us, np.full(10, z)])), [(0.002, -0.0034), (0.002, 0.0034), (0.0055, 0.0008), (0.0055, -0.0008)], (1, 0.1, 0), mirror=True)
    us = np.linspace(3.962, 4.060, 14)
    sweep("tail fin", "red lamp", side(np.column_stack([us, 1.2385 + 0 * us])), [(0.002, -0.0055), (0.010, -0.0015), (0.010, 0.0015), (0.002, 0.0055)], (1, 0, 0), mirror=True)


def lamps():
    panel("tail lamp", "gloss black", side, grown(rounded(OUTLINE, ROUND, 0.012), -0.0015), FACING, [WINDOW], roll=0.0030, deep=0.05, sunk=-0.002, cell=0.012, mirror=True)
    lights()
    window()
    ribs()
