"""The gill in the wing of the square-nosed ute, behind its wheel: a hollow pressed into the metal, and in it slats, a raised plate and a bright hook round its
fore edge. Traced from a photograph taken straight at it, whose scale the wheel beside it gives."""
import numpy as np

from cab import LEFT
from panels import grown, inside, panel, rounded, sweep
from ute_6_skin import wing


def _at(traced):  # from the tracing to (y, z)
    a, b = np.array(traced, float).T
    return np.column_stack([1.1027 - (850 + a / 1.484) / 2121, 0.388 + (1944 - 330 - b / 1.484) / 2121])


HOLLOW = rounded(_at([(200, 105), (640, 117), (725, 150), (792, 215), (802, 270), (790, 520), (740, 595), (560, 775), (440, 852), (180, 852), (188, 300)]), [0.02, 0.05, 0.03, 0.03, 0.03, 0.03, 0.03, 0.05, 0.04, 0.02, 0.2], 0.012)
DEEP, SLOPE = 0.008, 0.013  # the hollow, and how far in from its edge it reaches that


def _from_edge(points):  # how far inside HOLLOW, 0 beyond it
    a, b = HOLLOW[None], np.roll(HOLLOW, -1, 0)[None]
    along = np.clip(((points[:, None] - a) * (b - a)).sum(2) / ((b - a) ** 2).sum(2), 0, 1)
    return np.linalg.norm(points[:, None] - a - along[..., None] * (b - a), axis=2).min(1) * inside(points, HOLLOW)


def pressed_wing(uv):
    t = np.clip(_from_edge(uv) / SLOPE, 0, 1)
    return wing(uv) - np.column_stack([DEEP * t * t * (3 - 2 * t), np.zeros((len(uv), 2))])


def folds():  # along which the metal of the wing bends, for panel()
    rings = [HOLLOW, grown(HOLLOW, -SLOPE / 2), grown(HOLLOW, -SLOPE)]
    return [(a, b) for ring in rings for a, b in zip(ring, np.roll(ring, -1, 0)) if np.linalg.norm(b - a) > 0.002]


def gill():
    whole = rounded(_at([(400, 140), (650, 142), (704, 165), (754, 218), (770, 262), (763, 470), (748, 522), (703, 582), (502, 773), (455, 792), (383, 795), (353, 765), (342, 730), (354, 460), (356, 185), (370, 160)]), [0.01, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.02, 0.012, 0.012, 0.02, 0.2, 0.012, 0.01], 0.01)
    opening = rounded(_at([(372, 197), (414, 197), (409, 398), (432, 442), (540, 588), (524, 626), (450, 690), (360, 690), (368, 460)]), [0.003, 0.003, 0.02, 0.02, 0.006, 0.008, 0.008, 0.003, 0.2], 0.01)
    hook = rounded(_at([(482, 145), (650, 147), (700, 170), (747, 222), (762, 264), (756, 470), (741, 517), (696, 577), (498, 767), (455, 785), (387, 789), (406, 749), (480, 748), (500, 737), (688, 524), (711, 470), (717, 272), (699, 236), (654, 199), (608, 183), (531, 182)]), [0.002, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.03, 0.02, 0.002, 0.002, 0.01, 0.02, 0.03, 0.03, 0.03, 0.03, 0.03, 0.006, 0.002], 0.005)
    plate = rounded(_at([(440, 215), (625, 217), (672, 245), (694, 285), (690, 455), (668, 512), (606, 584), (448, 412), (434, 380)]), [0.01, 0.02, 0.02, 0.02, 0.02, 0.02, 0.006, 0.03, 0.02], 0.01)
    panel("gill", "black plastic", pressed_wing, whole, LEFT, [opening], roll=0.0016, deep=0.012, sunk=-0.0045, cell=0.012, mirror=True)
    panel("gill dark", "hollow", pressed_wing, grown(opening, 0.003), LEFT, roll=0.0005, deep=0.001, sunk=-0.0010, cell=0.03, mirror=True)
    panel("gill plate", "black plastic", pressed_wing, plate, LEFT, roll=0.0025, deep=0.004, sunk=-0.0068, cell=0.012, mirror=True)
    panel("gill badge place", "satin black", pressed_wing, rounded(_at([(464, 298), (680, 298), (680, 378), (464, 378)]), 0.001), LEFT, roll=0.0004, deep=0.001, sunk=-0.0072, cell=0.02, mirror=True)
    panel("gill hook", "chrome", pressed_wing, hook, LEFT, roll=0.0018, deep=0.006, sunk=-0.0075, cell=0.012, mirror=True)
    for height, end in ((217, 415), (296, 413), (373, 412), (451, 442), (527, 498), (605, 536)):
        (fore, z), (aft, _) = _at([(end, height), (373, height)])
        ys = np.linspace(fore, aft, 6)
        sweep("gill slat", "black plastic", pressed_wing(np.column_stack([ys, np.full(6, z)])) + (0.0035, 0, 0), [(-0.0016, -0.003), (0.0016, -0.003), (0.0016, 0.0008), (-0.0016, 0.0008)], LEFT, mirror=True)
    for height in (262, 402):  # two grooves across the plate
        ys = _at([(468, height), (672, height)])
        sweep("gill groove", "dark", pressed_wing(np.linspace(ys[0], ys[1], 6)) + (0.0068, 0, 0), [(-0.0022, -0.0006), (0.0022, -0.0006), (0.0, 0.0002)], LEFT, mirror=True)
