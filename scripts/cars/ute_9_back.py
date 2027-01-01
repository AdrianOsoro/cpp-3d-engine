"""The black bumper below the tailgate of the rounder ute's successor: flat faces with a step at each corner, a hollow for the number plate and a step across
below it. Every corner was worked out from two photographs or more. Corners are (x, y, z) in metres."""
import numpy as np

from panels import block, box, panel, rounded, turned

STUFF, HIND = "black plastic", (0, 1, 0)
PLATE_AT = 4.142, 0.674  # the number plate's y, and the height of its middle


def lugs(places, size):
    """The raised treads of a step: a flat one at each place."""
    wide, long, high = size
    for x, y, z in places:
        block("step tread", STUFF, [(x + a * wide * k, y + b * long * k, z + h) for a in (-0.5, 0.5) for b in (-0.5, 0.5) for h, k in ((-0.004, 1.0), (high, 0.72))], 0.0008, True)


def eye(at, way):  # one of those with which the car feels its way backwards
    way = np.array(way) / np.linalg.norm(way)
    for stuff, far, wide in (("dark", 0.0015, 0.0150), ("satin black", 0.0040, 0.0120)):
        turned("bumper eye", stuff, at, tuple(way), [(-0.006, wide), (far - 0.001, wide), (far, wide - 0.001), (far, 0.0)], 28, mirror=True)


def corner():
    """What closes the bumper at the side: a bevel along its top, an upright face turned outwards, and a face below that draws in."""
    block("bumper corner", STUFF, [
        (0.715, 4.240, 0.786), (0.866, 4.171, 0.786), (0.866, 4.118, 0.783), (0.640, 4.118, 0.786), (0.681, 4.300, 0.757),
        (0.744, 4.322, 0.747), (0.888, 4.222, 0.744), (0.897, 4.115, 0.738), (0.738, 4.322, 0.645), (0.880, 4.214, 0.645), (0.887, 4.112, 0.640),
        (0.700, 4.270, 0.556), (0.833, 4.165, 0.578), (0.842, 4.108, 0.575), (0.640, 4.110, 0.556)], 0.0045, True)
    eye((0.812, 4.270, 0.668), (0.55, 0.83, 0))


def beside_plate():
    """The straight part: a panel that stands a little proud, and inwards of it a face with an eye, which turns into the wall of the hollow."""
    block("bumper back", STUFF, [
        (0.700, 4.308, 0.757), (0.376, 4.300, 0.752), (0.700, 4.326, 0.735), (0.474, 4.332, 0.729), (0.373, 4.303, 0.738), (0.700, 4.326, 0.600), (0.441, 4.324, 0.588), (0.343, 4.303, 0.600),
        (0.292, 4.128, 0.752), (0.264, 4.150, 0.592), (0.700, 4.120, 0.757), (0.700, 4.120, 0.560), (0.700, 4.275, 0.560), (0.440, 4.290, 0.552), (0.330, 4.140, 0.560)], 0.0045, True)
    block("bumper panel", STUFF, [(0.760, 4.300, 0.727), (0.690, 4.3315, 0.727), (0.478, 4.3365, 0.719), (0.446, 4.3295, 0.594), (0.705, 4.3315, 0.610), (0.690, 4.290, 0.727), (0.480, 4.290, 0.719), (0.450, 4.290, 0.594), (0.705, 4.290, 0.610)], 0.0030, True)
    lugs([(x, y, 0.7565) for x in np.arange(0.425, 0.68, 0.050) for y in (4.222, 4.252, 4.282)], (0.040, 0.021, 0.0045))
    eye((0.392, 4.3095, 0.632), (-0.30, 0.95, 0))


def side_step():
    """In front of the corner: a post, a rail under the paint, a second post that slants, and between them a foothold."""
    under = lambda y: 0.740 + 0.108 * (y - 3.724)  # the paint's lower edge  # noqa: E731
    block("bumper post", STUFF, [(0.866, 4.098, under(4.098)), (0.866, 3.925, under(3.925)), (0.893, 4.060, 0.734), (0.893, 3.955, 0.722), (0.888, 4.052, 0.612), (0.888, 3.958, 0.605), (0.845, 4.060, 0.535), (0.845, 3.975, 0.528),
                                 (0.740, 4.098, under(4.098)), (0.740, 3.925, under(3.925)), (0.740, 4.050, 0.535), (0.740, 3.975, 0.528)], 0.0045, True)
    block("bumper rail", STUFF, [(0.870, 3.970, under(3.970)), (0.870, 3.728, under(3.728)), (0.894, 3.970, 0.738), (0.894, 3.740, 0.722), (0.880, 3.970, 0.718), (0.880, 3.746, 0.702), (0.780, 3.970, under(3.970)), (0.780, 3.728, under(3.728)), (0.780, 3.970, 0.718), (0.780, 3.746, 0.702)], 0.0035, True)
    block("bumper slant", STUFF, [(0.870, 3.732, 0.741), (0.870, 3.690, 0.722), (0.870, 3.628, 0.592), (0.894, 3.748, 0.722), (0.894, 3.705, 0.704), (0.894, 3.650, 0.592), (0.880, 3.760, 0.700), (0.880, 3.700, 0.560), (0.870, 3.640, 0.540), (0.780, 3.732, 0.741), (0.780, 3.628, 0.592), (0.780, 3.760, 0.700), (0.780, 3.700, 0.560)], 0.0035, True)
    block("bumper foot", STUFF, [(0.880, 3.580, 0.588), (0.880, 3.655, 0.592), (0.892, 3.580, 0.572), (0.892, 3.660, 0.576), (0.870, 3.580, 0.490), (0.870, 3.720, 0.490), (0.885, 3.712, 0.535), (0.760, 3.580, 0.588), (0.760, 3.655, 0.592), (0.760, 3.720, 0.490), (0.760, 3.580, 0.490)], 0.0035, True)
    block("foothold", STUFF, [(0.872, 3.680, 0.537), (0.872, 3.965, 0.573), (0.889, 3.685, 0.526), (0.889, 3.930, 0.560), (0.868, 3.705, 0.487), (0.868, 3.945, 0.518), (0.700, 3.680, 0.537), (0.700, 3.965, 0.573), (0.700, 3.705, 0.487), (0.700, 3.945, 0.518)], 0.0035, True)
    lugs([(x, y, 0.537 + 0.126 * (y - 3.680)) for x in (0.770, 0.806, 0.842) for y in np.arange(3.735, 3.95, 0.046)], (0.030, 0.036, 0.0055))
    block("foothold's wall", "grey plastic", [(x, y, z) for x in (0.700, 0.715) for y, z in ((3.690, 0.520), (3.970, 0.550), (3.970, 0.745), (3.690, 0.715))], 0.002, True)


def middle():
    y, z = PLATE_AT
    wall = lambda uv: np.stack([uv[:, 0], np.full(len(uv), y - 0.006), uv[:, 1]], 1)  # noqa: E731
    panel("plate wall", STUFF, wall, rounded([(-0.345, 0.555), (0.345, 0.555), (0.345, 0.768), (-0.345, 0.768)], 0.01), HIND, roll=0.003, deep=0.02, cell=0.05)
    box("rear plate", "gloss black", (-0.186, y - 0.002, z - 0.067), (0.186, y + 0.003, z + 0.067), 0.002)
    for x in (0.215, -0.215):
        box("plate lamp", "white lamp", (x - 0.022, y, 0.752), (x + 0.022, y + 0.026, 0.764), 0.004)
    half = [(0.318, 4.120, 0.590), (0.318, 4.318, 0.575), (0.318, 4.333, 0.568), (0.318, 4.330, 0.545), (0.318, 4.280, 0.532), (0.318, 4.120, 0.532)]
    block("rear step", STUFF, [(s * x, y, z) for s in (1, -1) for x, y, z in half], 0.004)
    block("rear step's end", STUFF, [(0.312, 4.332, 0.569), (0.421, 4.333, 0.590), (0.343, 4.300, 0.601), (0.312, 4.180, 0.588), (0.345, 4.180, 0.600), (0.312, 4.329, 0.545), (0.436, 4.325, 0.556), (0.436, 4.240, 0.545), (0.312, 4.240, 0.535)], 0.003, True)
    lugs([(x, y, 0.5895 - 0.076 * (y - 4.120)) for x in np.arange(0.0325, 0.30, 0.065) for y in (4.222, 4.254, 4.286)], (0.052, 0.023, 0.0050))


def below():
    """The beam that carries the bumper, the socket for a tow ball with its cap, mud flaps and the exhaust's end."""
    box("tow bar", STUFF, (-0.56, 4.02, 0.455), (0.56, 4.10, 0.530), 0.008)
    box("tow socket", STUFF, (-0.046, 4.05, 0.452), (0.046, 4.345, 0.532), 0.006)
    box("tow cap", "grey plastic", (-0.035, 4.340, 0.457), (0.035, 4.352, 0.527), 0.004)
    for x in (0.47, 0.53):
        for z in (0.475, 0.512):
            turned("beam bolt", "chrome", (x, 4.100, z), HIND, [(-0.004, 0.011), (0.007, 0.0105), (0.008, 0.0)], 6, mirror=True)
    shape = rounded([(0.670, 0.330), (0.715, 0.268), (0.880, 0.272), (0.935, 0.325), (0.955, 0.420), (0.945, 0.560), (0.660, 0.590)], [0.03, 0.04, 0.04, 0.05, 0.06, 0.02, 0.02], 0.012)
    for back, way in ((3.560, 1), (3.568, -1)):
        panel("rear flap", "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + 0.06 * (0.5 - uv[:, 1]), uv[:, 1]], 1), shape, (0, -way, 0), deep=0.006, mirror=True)
    turned("tail pipe", "exhaust steel", (-0.480, 4.060, 0.440), (-0.2, 0.95, -0.24), [(-0.16, 0.032), (0.0, 0.032), (0.0, 0.0295), (-0.16, 0.0295)], 32)


def bumper():
    for build in (corner, beside_plate, side_step, middle, below):
        build()
    box("behind the bumper", "dark", (-0.80, 3.98, 0.60), (0.80, 4.125, 0.765), 0.02)
