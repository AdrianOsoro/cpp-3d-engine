"""The square-nosed ute's tub: its sides, tailgate and lamps, and the bar behind the cab."""
import numpy as np

from cab import LEFT, wheel_house
from panels import box, circle, grown, panel, ring, rounded, smooth, sweep, turned
from s70_skin import table
from signs import pressed_letters
from tub import bent, inner_tub
from ute_6_bumper import bumper
from ute_6_nose import arch
from ute_6_skin import AXLES, GAP, side, tail, u_behind

HIND = (0, 1, 0)
FRONT, FLOOR, HIGH, GATE = 2.770, 0.870, 1.360, 0.717  # the tub's fore end within, floor and edge; half the tailgate
FORE = [(2.714, HIGH), (2.712, 1.331), (2.700, 1.182), (2.682, 0.965), (2.657, 0.718), (2.640, 0.462)]  # the fore edge of its sides
ARCH = [(2.783, 0.455), (2.799, 0.666), (2.846, 0.791), (2.936, 0.900), (3.077, 0.966), (3.221, 0.985), (3.367, 0.972), (3.518, 0.908), (3.647, 0.786), (3.726, 0.655), (3.760, 0.480)]
FLARE = [(2.698, 0.455), (2.708, 0.560), (2.738, 0.720), (2.827, 0.896), (2.938, 0.984), (3.079, 1.036), (3.223, 1.053), (3.392, 1.038), (3.546, 0.968), (3.671, 0.848), (3.752, 0.722), (3.795, 0.600), (3.812, 0.480)]
IN, OUT = smooth(ARCH), smooth(FLARE)
LOW = table([(3.70, 0.758), (3.97, 0.768), (4.60, 0.786)], 0.03)  # the painted side's lower edge behind the wheel
INNER = float(u_behind(GATE)) - 0.002


def lamp_line():  # (u, z)
    return rounded([(4.212, 0.960), (4.226, 0.926), (4.285, 0.902), (INNER, 0.899), (INNER, 1.279), (4.258, 1.279), (4.221, 1.252), (4.212, 1.220), (4.207, 1.100)], [0.04, 0.04, 0.05, 0.010, 0.010, 0.03, 0.03, 0.04, 0.5], 0.015)


def sides():
    lamp = grown(lamp_line(), 0.0022)
    seam = lamp[lamp[:, 0] < INNER - 0.004]  # the lamp's outline without its inner edge, from below round the front to above
    k = int(np.argmax(np.linalg.norm(seam - np.roll(seam, 1, 0), axis=1)))
    seam = np.roll(seam, -k, 0)
    if seam[0, 1] > seam[-1, 1]:
        seam = seam[::-1]
    out = [p for p in OUT if p[1] > LOW(p[0]) or p[0] < AXLES]
    inner = INNER + 0.002
    line = [*FORE[::-1], (inner, HIGH), (inner, 1.2815), *seam[::-1], (inner, 0.8965), (inner, float(LOW(4.4))), (4.10, float(LOW(4.1))), (out[-1][0] + 0.004, float(LOW(3.75))), *out[::-1]]
    radii = [0.02, 0.4, 0.4, 0.4, 0.2, 0.01, 0.012, 0.004, *[0.0] * len(seam), 0.004, 0.015, 0.3, 0.01, *[0.0] * (len(out) - 1), 0.01]
    panel("tub side", "paint", side, grown(rounded(line, radii, 0.02), -GAP), LEFT, cell=0.020, deep=0.03, mirror=True)
    arch(side, IN, OUT)
    wheel_house(side, IN, (AXLES, 0.42))
    flap = rounded([(2.868, 1.080), (2.892, 1.052), (2.995, 1.054), (3.090, 1.090), (3.097, 1.168), (3.066, 1.201), (2.892, 1.196), (2.868, 1.168)], 0.02)
    panel("fuel flap", "paint", side, flap, LEFT, roll=0.004, deep=0.004, sunk=-0.0022)
    # Black below the paint, with a step let into it ahead of the bumper.
    hollow = rounded([(3.960, 0.555), (4.230, 0.580), (4.230, 0.700), (3.930, 0.690)], 0.03)
    low = rounded([(3.813, 0.480), (3.840, 0.470), (4.300, 0.530), (4.420, 0.560), (4.420, float(LOW(4.4))), (4.10, float(LOW(4.1))), (3.740, float(LOW(3.74))), (3.754, 0.722), (3.797, 0.600)], [0.01, 0.02, 0.05, 0.02, 0.01, 0.3, 0.004, 0.05, 0.05], 0.02)
    panel("under the paint", "black plastic", side, grown(low, -GAP), LEFT, [hollow], cell=0.02, deep=0.05, sunk=0.004, mirror=True)
    panel("step's hollow", "dark", side, grown(hollow, 0.01), LEFT, sunk=0.11, cell=0.04, mirror=True)
    box("corner step", "black plastic", (0.74, 3.96, 0.545), (0.868, 4.24, 0.572), 0.006, True)
    us = np.linspace(FORE[0][0] + 0.01, INNER - 0.005, 90)
    at = side(np.column_stack([us, np.full(90, HIGH - 0.004)]))
    way = np.gradient(at[:, :2], axis=0)
    inwards = np.column_stack([-way[:, 1], way[:, 0]]) / np.linalg.norm(way, axis=1)[:, None]
    sweep("tub rail", "black plastic", at + np.column_stack([0.032 * inwards, np.full(90, 0.004)]), [(-0.034, -0.012), (0.034, -0.012), (0.034, 0.014), (0.027, 0.022), (-0.027, 0.022), (-0.034, 0.014)], mirror=True)


PRESS_TOP = [(0, 1.017), (0.30, 1.018), (0.477, 1.016), (0.540, 1.012), (0.569, 1.005), (0.598, 0.987), (0.628, 0.951), (0.649, 0.920), (0.659, 0.899)]  # the line pressed across the tailgate, (x, z)
PRESS_FOOT = [(0, 0.965), (0.30, 0.967), (0.480, 0.966), (0.543, 0.961), (0.584, 0.950), (0.614, 0.936), (0.640, 0.915), (0.659, 0.899)]  # and where the metal comes out again
LEVEL, LEAN, CHIN = 0.899, 0.20, 0.818  # from that foot down the face leans outwards, and is level with the metal above at LEVEL; at CHIN it turns back in
GATE_TOP = 1.362
LIP = table([(1.10, 0), (1.215, 0), (1.262, 0.0035), (1.292, 0.0055), (1.330, -0.0030), (1.350, -0.0065), (1.40, -0.0070)], 0.012)  # a hollow along its upper edge, under a lip


def soft(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def pressed():
    """The tailgate's skin."""
    flat = tail()
    (top_x, top_z), (foot_x, foot_z) = np.array(PRESS_TOP).T, np.array(PRESS_FOOT).T

    def skin(uv):
        x, z = np.abs(uv[:, 0]), uv[:, 1]
        top, foot = np.interp(x, top_x, top_z), np.interp(x, foot_x, foot_z)
        lower = LEAN * (np.maximum(z, CHIN) - LEVEL) + 0.40 * np.maximum(CHIN - z, 0)
        step = LEAN * (foot - LEVEL) * np.clip((top - z) / np.maximum(top - foot, 1e-6), 0, 1)
        lip = LIP(z) * soft((0.705 - x) / 0.20)
        inwards = np.where(z < foot, lower, np.where(x < top_x[-1], step, 0)) + lip
        return flat(uv) - np.stack([np.zeros(len(uv)), inwards, np.zeros(len(uv))], 1)
    return skin


def tailgate():
    skin = pressed()
    # The panel that holds handle and lamp takes the middle out of its upper edge.
    grip = [(0.141, 1.249), (0.160, 1.256), (0.186, 1.291), (0.192, GATE_TOP)]
    left = [(-x, z) for x, z in grip]
    line = rounded([(GATE, 0.792), (GATE, GATE_TOP), *grip[::-1], *left, (-GATE, GATE_TOP), (-GATE, 0.792)], [0.014, 0.006, 0.003, 0.02, 0.01, 0.01, 0.01, 0.01, 0.02, 0.003, 0.006, 0.014], 0.02)
    folds = [pair for bend in (PRESS_TOP, PRESS_FOOT, [(0.659, LEVEL), (GATE, LEVEL)]) for pair in zip(bend, bend[1:])]
    folds += [((-a[0], a[1]), (-b[0], b[1])) for a, b in folds]
    letters = pressed_letters("ute_6", "tailgate")
    holes = [grown(rounded(letter[0], 0.002, 0.004), -0.0035) for letter in letters]
    panel("tailgate", "paint", skin, grown(line, -GAP), HIND, holes, cell=0.012, roll=0.005, deep=0.0055 if letters else 0.04, creases=(CHIN, 1.255, 1.280, 1.305, 1.330), folds=folds)
    for outer, *within in letters:
        panel("tailgate letter", "paint", skin, grown(rounded(outer, 0.002, 0.004), 0.004), HIND, roll=0.0005, deep=0.001, sunk=0.0049, cell=0.012)
        for line in within:
            panel("tailgate letter", "paint", skin, grown(rounded(line, 0.002, 0.004), 0.0035), HIND, roll=0.005, deep=0.0055, cell=0.012)
    hand = rounded([(-0.103, 1.320), (0.103, 1.320), (0.102, 1.290), (0.083, 1.260), (-0.083, 1.260), (-0.102, 1.290)], 0.010)
    lamp = rounded([(-0.106, 1.335), (0.106, 1.335), (0.106, 1.353), (-0.106, 1.353)], 0.003)
    panel("grip", "black plastic", tail(), grown(rounded([*grip, *left[::-1]], [0.01, 0.01, 0.02, 0.003, 0.003, 0.02, 0.01, 0.01], 0.015), -0.001), HIND, [hand, lamp], roll=0.004, deep=0.03, sunk=-0.006, cell=0.02)
    panel("behind the grip", "dark", tail(-0.040), grown(hand, 0.01), HIND)
    box("grip's bar", "gloss black", (-0.100, 4.352, 1.296), (0.100, 4.380, 1.318), 0.005)
    panel("third brake lamp", "red lamp", tail(), grown(lamp, -0.0005), HIND, roll=0.002, deep=0.012, sunk=-0.004, cell=0.02)
    xs = np.linspace(-GATE + 0.004, GATE - 0.004, 40)
    sweep("gate rail", "black plastic", tail(-0.026)(np.column_stack([xs, np.full(40, GATE_TOP)])), [(-0.036, 0.0), (0.036, 0.0), (0.036, 0.016), (0.030, 0.024), (-0.030, 0.024), (-0.036, 0.016)])
    box("gate within", "black plastic", (-0.69, 4.300, FLOOR), (0.69, 4.322, 1.358), 0.006)
    oval = lambda wide, high: circle((0, 0), 1, 96) * (wide, high) + (0, 1.137)  # noqa: E731
    panel("rear badge", "satin black", tail(), oval(0.151, 0.070), HIND, roll=0.012, deep=0.016, sunk=-0.013, cell=0.02)
    sweep("rear badge ring", "chrome", tail(0.014)(oval(0.116, 0.045)), [(-0.006, -0.004), (0.006, -0.004), (0.004, 0.004), (-0.004, 0.004)], HIND, closed=True)
    turned("reversing camera", "gloss black", (0, 4.400, 1.076), (0, 1, -0.35), [(-0.006, 0.010), (0.004, 0.010), (0.007, 0.007), (0.007, 0.0)], 24)


def lamps():
    """Smoked glass right round the corner; lying in it two red bands that run round a clear field and a red one, and further out a black hollow."""
    line, facing = lamp_line(), (0.5, 0.8, 0)
    upper = rounded([(4.423, 1.259), (4.303, 1.261), (4.265, 1.248), (4.247, 1.217), (4.245, 1.184), (4.271, 1.165), (4.325, 1.146), (4.353, 1.146), (4.343, 1.158), (4.313, 1.174), (4.299, 1.187), (4.304, 1.237), (4.423, 1.236)], [0.003, 0.02, 0.02, 0.03, 0.015, 0.03, 0.01, 0.003, 0.01, 0.02, 0.012, 0.010, 0.003], 0.012)
    lower = rounded([(4.350, 1.050), (4.306, 1.041), (4.252, 1.027), (4.240, 1.003), (4.237, 0.962), (4.244, 0.933), (4.263, 0.921), (4.423, 0.920), (4.423, 0.951), (4.308, 0.953), (4.296, 0.969), (4.296, 1.008), (4.312, 1.030)], [0.003, 0.02, 0.02, 0.02, 0.03, 0.02, 0.02, 0.003, 0.003, 0.012, 0.012, 0.015, 0.015], 0.012)
    clear = rounded([(4.313, 1.230), (4.417, 1.229), (4.416, 1.057), (4.362, 1.057), (4.362, 1.148), (4.344, 1.164), (4.313, 1.181)], [0.006, 0.006, 0.006, 0.006, 0.01, 0.01, 0.01], 0.012)
    red = rounded([(4.317, 1.026), (4.352, 1.044), (4.421, 1.044), (4.421, 0.957), (4.312, 0.959), (4.303, 0.973), (4.303, 1.004)], 0.008, 0.012)
    black = rounded([(4.226, 1.158), (4.264, 1.157), (4.338, 1.132), (4.341, 1.074), (4.264, 1.047), (4.226, 1.036)], [0.008, 0.02, 0.012, 0.012, 0.02, 0.008], 0.012)
    panel("tail lamp", "smoked lamp", side, grown(line, -0.0015), facing, [clear, black], roll=0.0035, deep=0.05, sunk=-0.004, cell=0.012, mirror=True)
    for band in (upper, lower):
        panel("tail lamp light", "red lamp", side, band, facing, roll=0.0012, deep=0.003, sunk=-0.0056, cell=0.012, mirror=True)
    panel("tail lamp field", "dark red lamp", side, red, facing, roll=0.0012, deep=0.003, sunk=-0.0050, cell=0.012, mirror=True)
    panel("tail lamp hollow", "gloss black", side, grown(black, 0.004), facing, roll=0.002, deep=0.01, sunk=0.006, cell=0.012, mirror=True)
    panel("tail lamp bowl", "letters", side, grown(clear, 0.004), facing, roll=0.002, deep=0.01, sunk=0.010, cell=0.012, mirror=True)
    for z in np.arange(1.066, 1.226, 0.0105):
        fore = np.interp(z, [1.057, 1.148, 1.164, 1.181, 1.230], [4.361, 4.361, 4.343, 4.312, 4.312])
        us = np.linspace(fore, 4.417, 8)
        sweep("tail lamp prism", "letters", side(np.column_stack([us, np.full(8, z)])) - (0.003, 0.005, 0), [(-0.0045, -0.001), (0.0045, -0.001), (0, 0.0035)], (0.3, 0.95, 0), mirror=True)
    panel("tail lamp cover", "clear", side, grown(clear, -0.001), facing, roll=0.001, deep=0.002, sunk=-0.003, cell=0.02, mirror=True)


def sports_bar():
    """A tube over the cab's back, and one drawn out along either side of the tub."""
    foot = GATE_TOP + 0.018
    hoop = np.array([(0.768, 2.835, foot), (0.762, 2.828, 1.430), (0.712, 2.793, 1.625), (0.640, 2.772, 1.735), (0.545, 2.765, 1.783), (0, 2.765, 1.790)])
    sweep("bar", "satin black", bent(np.concatenate([hoop, (hoop * (-1, 1, 1))[-2::-1]]), 120, 10), ring(0.036, 20), (0, 1, 0))
    sweep("bar leg", "satin black", bent([(0.738, 2.810, 1.530), (0.756, 3.150, 1.512), (0.761, 3.420, 1.492), (0.772, 3.584, foot)], 60, 24), ring(0.029, 18), (1, 0, 0), mirror=True)
    for y, wide in ((2.835, 0.052), (3.584, 0.044)):
        turned("bar foot", "satin black", (0.768, y, foot - 0.006), (0, 0, 1), [(0, 0), (0, wide), (0.006, wide), (0.012, wide - 0.008), (0.012, 0)], 28, mirror=True)


def flaps():
    for back, way in ((3.710, 1), (3.718, -1)):
        panel("rear flap", "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + 0.10 * (0.5 - uv[:, 1]), uv[:, 1]], 1), rounded([(0.655, 0.24), (0.930, 0.24), (0.920, 0.50), (0.655, 0.54)], 0.02), (0, -way, 0), deep=0.006, mirror=True)


def tray():
    sides()
    inner_tub(FRONT, 4.31, FLOOR, HIGH, AXLES, 0.765)
    tailgate()
    lamps()
    bumper()
    flaps()
    sports_bar()
