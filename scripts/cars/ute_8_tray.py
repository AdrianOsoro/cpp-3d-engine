"""The rounder ute's tub: its sides and tailgate, both rolled over at the top, and the bar behind the cab."""
import numpy as np

from cab import LEFT, wheel_house
from panels import box, grown, panel, ring, rounded, smooth, sweep
from pressing import Pressed
from tub import bent, inner_tub
from ute_8_back import bumper
from ute_8_skin import AXLES, GAP, SKIN, side, tail, u_behind
from ute_8_tail import ROUND as LAMP_ROUND, WEDGE, lamps

HIND = (0, 1, 0)
FRONT, FLOOR, GATE = 2.548, 0.865, 0.688  # the tub's fore end and floor; half the tailgate
BENDS, EDGE, OVER = 1.292, 1.344, 0.110  # where the metal begins to roll over, how high it gets, and how far it goes on along itself
ARCH = [(2.585, 0.500), (2.605, 0.600), (2.665, 0.735), (2.790, 0.862), (2.965, 0.925), (3.165, 0.925), (3.330, 0.862), (3.440, 0.735), (3.495, 0.560)]
ROUND = smooth(ARCH)


def rolled(at, out, lean, v):
    """Metal that goes on beyond its edge at `at` in a round bend, and then lies flat, inwards. `out`: outwards there; `lean`: at which angle it arrives, from
    upright; `v`: how far on, as a share of all of it."""
    bend = (EDGE - at[:, 2]) / (1 - np.sin(lean))  # its radius
    turn = lean + np.minimum(v / 0.65, 1) * (np.pi / 2 - lean)
    inwards = bend * (np.cos(lean) - np.cos(turn)) + 0.040 * np.maximum(v - 0.65, 0) / 0.35
    return at + np.column_stack([-out * inwards[:, None], bend * (np.sin(turn) - np.sin(lean))])


def tub_side(uv):
    low = side(np.column_stack([uv[:, 0], np.minimum(uv[:, 1], BENDS)]))
    edge, before = side(np.column_stack([uv[:, 0], np.full(len(uv), BENDS)])), side(np.column_stack([uv[:, 0], np.full(len(uv), BENDS - 0.012)]))
    lean = np.arctan(np.linalg.norm((edge - before)[:, :2], axis=1) / 0.012)
    out = np.column_stack(SKIN.round_at(uv[:, 0])[2:])
    beyond = uv[:, 1] > BENDS
    low[beyond] = rolled(edge, out, lean, (uv[:, 1] - BENDS) / OVER)[beyond]
    return low


def gate_skin(uv):
    low = tail()(np.column_stack([uv[:, 0], np.minimum(uv[:, 1], BENDS + 0.016)]))
    beyond = uv[:, 1] > BENDS + 0.016
    if beyond.any():
        edge = tail()(np.column_stack([uv[:, 0], np.full(len(uv), BENDS + 0.016)]))
        low[beyond] = rolled(edge, np.tile((0.0, 1.0), (len(uv), 1)), np.full(len(uv), 0.12), (uv[:, 1] - BENDS - 0.016) / OVER)[beyond]
    return low


def sides():
    inner = float(u_behind(GATE + 0.003))
    top = BENDS + OVER
    line = rounded([(FRONT, 0.450), (2.580, 0.450), *ROUND, (3.520, 0.525), (4.040, 0.575), (float(u_behind(0.72)), 0.600), (inner, 0.700), (inner, 0.884), *WEDGE, (inner, 1.277), (inner, top), (FRONT, top)],
                   [0.02, 0.03, 0.03, *[0.0] * (len(ROUND) - 2), 0.03, 0.03, 0.1, 0.02, 0.01, 0.004, *LAMP_ROUND, 0.004, 0.006, 0.006], 0.012)
    panel("tub side", "paint", tub_side, grown(line, -GAP), (1, 0, 0.5), cell=0.018, deep=0.03, creases=(BENDS,), mirror=True)
    wheel_house(side, ROUND, (AXLES, 0.42))
    flap = rounded([(2.700, 1.000), (2.905, 1.000), (2.905, 1.162), (2.700, 1.162)], 0.03)
    panel("fuel flap", "paint", side, flap, LEFT, roll=0.004, deep=0.004, sunk=-0.0022)


def tailgate():
    # Round the handle the metal is pressed in, wide at the top and narrow at the foot.
    hollow = rounded([(-0.320, 1.345), (-0.205, 1.170), (-0.158, 1.103), (-0.138, 1.094), (0.138, 1.094), (0.158, 1.103), (0.205, 1.170), (0.320, 1.345)], [0.01, 0.05, 0.03, 0.02, 0.02, 0.03, 0.05, 0.01], 0.012)
    skin = Pressed(gate_skin, hollow, 0.006, 0.014, (0, -1, 0))
    gate = rounded([(-GATE, 0.810), (GATE, 0.810), (GATE, BENDS + 0.016 + OVER), (-GATE, BENDS + 0.016 + OVER)], [0.018, 0.018, 0.006, 0.006], 0.02)
    grip = rounded([(-0.224, 1.211), (0.224, 1.211), (0.216, 1.200), (0.150, 1.118), (0.134, 1.111), (-0.134, 1.111), (-0.150, 1.118), (-0.216, 1.200)], 0.006, 0.012)
    panel("tailgate", "paint", skin, grown(gate, -GAP), (0, 1, 0.6), [grip], cell=0.022, deep=0.04, folds=skin.folds(), creases=(BENDS + 0.016,))
    # The handle: a grey plate, in it a bar to pull and under that a dark hollow; beside it the eye of the camera.
    at = lambda out: lambda uv: skin(uv) + (0, out, 0)  # noqa: E731
    hole = rounded([(-0.166, 1.163), (0.166, 1.163), (0.130, 1.1215), (-0.130, 1.1215)], 0.006, 0.012)
    panel("gate handle", "grey plastic", at(0.010), grown(grip, -0.0012), HIND, [hole], roll=0.004, deep=0.03, cell=0.014)
    panel("behind the handle", "satin black", at(-0.030), grown(hole, 0.004), HIND, cell=0.03)
    bar_ = rounded([(-0.112, 1.200), (0.112, 1.200), (0.112, 1.158), (-0.112, 1.158)], 0.007, 0.01)
    panel("gate bar", "grey plastic", at(0.016), bar_, HIND, roll=0.004, deep=0.02, cell=0.012)
    box("gate eye", "gloss black", (0.128, 4.160, 1.166), (0.148, 4.178, 1.184), 0.004)
    lamp = rounded([(-0.186, 1.272), (0.186, 1.272), (0.192, 1.300), (0.184, 1.306), (-0.184, 1.306), (-0.192, 1.300)], 0.005, 0.01)
    panel("third brake lamp edge", "gloss black", at(0.0), lamp, HIND, [grown(lamp, -0.0045)], roll=0.002, deep=0.012, sunk=-0.007, cell=0.02)
    panel("third brake lamp", "red lamp", at(0.0), grown(lamp, -0.004), HIND, roll=0.003, deep=0.01, sunk=-0.006, cell=0.02)
    box("gate within", "black plastic", (-0.66, 4.085, FLOOR), (0.66, 4.110, EDGE - 0.012), 0.006)


def bar():
    """Bent tube behind the cab, its legs drawn out along the tub."""
    x, z = 0.758, EDGE + 0.006
    hoop = np.array([(x, 2.660, z), (x - 0.005, 2.655, 1.42), (0.70, 2.640, 1.62), (0.655, 2.635, 1.705), (0.565, 2.635, 1.748), (0.0, 2.635, 1.760)])
    whole = np.concatenate([hoop, (hoop * (-1, 1, 1))[-2::-1]])

    sweep("bar", "satin black", bent(whole, 110, 14), ring(0.038, 20), (0, 1, 0))
    leg = np.array([(0.668, 2.640, 1.690), (0.700, 2.78, 1.625), (0.748, 3.02, 1.46), (x, 3.24, 1.345), (x, 3.42, z + 0.022)])
    sweep("bar leg", "satin black", bent(leg, 40, 6), ring(0.030, 18), (1, 0, 0), mirror=True)
    box("bar foot", "satin black", (x - 0.040, 2.59, z - 0.006), (x + 0.040, 3.46, z + 0.012), 0.008, True)


def tray():
    sides()
    inner_tub(FRONT, 4.10, FLOOR, EDGE - 0.004, AXLES)
    for build in (tailgate, lamps, bumper, bar):
        build()
