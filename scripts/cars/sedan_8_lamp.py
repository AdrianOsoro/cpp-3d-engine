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


def bright_lines():
    """The day light, along the foot of the lamp and then up between its two halves; and from there the bright line that swings on round the indicator."""
    band = [(-1.019, 0.633), (-0.917, 0.648), (-0.840, 0.658), (-0.789, 0.670), (-0.776, 0.677), (-0.748, 0.697), (-0.701, 0.745), (-0.680, 0.764), (-0.713, 0.762), (-0.764, 0.719), (-0.787, 0.698), (-0.803, 0.687), (-0.841, 0.679), (-0.920, 0.669), (-0.982, 0.661)]
    part("day light", "day light", band, [0.003, 0.3, 0.3, 0.05, 0.03, 0.05, 0.3, 0.002, 0.003, 0.3, 0.05, 0.05, 0.3, 0.3, 0.015], 0.012)
    under = [(-0.780, 0.6675), (-0.673, 0.681), (-0.604, 0.689), (-0.565, 0.701), (-0.535, 0.718), (-0.504, 0.745), (-0.478, 0.763), (-0.443, 0.775), (-0.381, 0.783), (-0.335, 0.791)]
    over = [(-0.335, 0.797), (-0.380, 0.790), (-0.450, 0.783), (-0.493, 0.771), (-0.519, 0.754), (-0.549, 0.728), (-0.583, 0.705), (-0.611, 0.696), (-0.672, 0.688), (-0.744, 0.683), (-0.772, 0.675)]
    part("lamp swing", "chrome", [*under, *over], [0.002, *[0.06] * 8, 0.002, 0.002, *[0.06] * 8, 0.01, 0.002], 0.014, roll=0.0015)


def far_light():
    """A box of small steps, brighter towards its foot."""
    box = [(-0.882, 0.688), (-0.850, 0.746), (-0.831, 0.757), (-0.765, 0.761), (-0.738, 0.760), (-0.744, 0.746), (-0.776, 0.712), (-0.802, 0.693)]
    part("far light", "lamp bowl", box, [0.004, 0.03, 0.01, 0.05, 0.004, 0.01, 0.03, 0.01], 0.030, roll=0.003)
    for row in range(6):
        v = 0.699 + 0.0095 * row
        first, last = -0.868 + 0.58 * (v - 0.693), -0.793 + 0.86 * (v - 0.699)
        for k in range(8):
            u = first + (last - first) * (k + 0.1) / 8
            wide = (last - first) * 0.8 / 8
            part("light step", "chrome", [(u, v), (u + wide, v + 0.001), (u + wide + 0.004, v + 0.0075), (u + 0.004, v + 0.0065)], 0.0, 0.025, 0.006, 0.001)


def near_light():
    """A round lens in a dark box, and beside it five thin ribs."""
    box = [(-0.723, 0.690), (-0.668, 0.766), (-0.655, 0.769), (-0.582, 0.769), (-0.588, 0.744), (-0.614, 0.701), (-0.672, 0.694)]
    part("near light", "slate", box, [0.004, 0.006, 0.006, 0.006, 0.05, 0.01, 0.05], 0.036, roll=0.003)
    edge = rounded(box, [0.004, 0.006, 0.006, 0.006, 0.05, 0.01, 0.05], 0.012)
    part("near light's edge", "chrome", edge, 0.0, 0.026, 0.01, 0.001, [grown(edge, -0.0025)])
    for s in (1, -1):
        at, way = skin(np.array([(-0.642, 0.732)]))[0] * (s, 1, 1), np.array([s * 0.42, -0.90, 0.05])
        turned("lens ring", "gloss black", at - way * 0.040, way, [(-0.02, 0.034), (0.010, 0.034), (0.013, 0.031), (0.004, 0.025), (0.0, 0.0)], 48)
        turned("lamp lens", "lens", at - way * 0.040, way, [(0.004, 0.024), (0.011, 0.019), (0.016, 0.011), (0.018, 0.0)], 40)
    for start, end in (((-0.573, 0.751), (-0.511, 0.758)), ((-0.579, 0.742), (-0.523, 0.747)), ((-0.581, 0.733), (-0.532, 0.739)), ((-0.585, 0.724), (-0.540, 0.730)), ((-0.592, 0.716), (-0.551, 0.724))):
        inward = np.array([-0.6, 0.8, 0]) * 0.022
        sweep("lamp rib", "chrome", skin(np.linspace(start, end, 5)) + inward, ring(0.0014, 6), mirror=True)


def lamps():
    housing()
    bright_lines()
    far_light()
    near_light()
    turn = [(-0.552, 0.703), (-0.484, 0.714), (-0.424, 0.729), (-0.392, 0.750), (-0.352, 0.780), (-0.430, 0.770), (-0.470, 0.760), (-0.499, 0.742), (-0.528, 0.717)]
    part("indicator", "white lamp", turn, [0.003, 0.05, 0.03, 0.03, 0.003, 0.05, 0.03, 0.05, 0.05], 0.022, roll=0.003)
