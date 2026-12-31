"""The upright face of the 70 series' nose: the painted chin with its slots, the black frame with the net, and the holes for the round headlamps."""
import numpy as np

from lettering import word
from panels import box, circle, grown, panel, rounded, sweep, wedge
from s70_lamp import EYE, EYE_HIGH, HOLE, headlamp
from s70_skin import GAP, NOSE, NOSE_ROUND, NOSE_WIDE, front

AHEAD = (0, -1, 0)
CHIN, FACE_LOW, FACE_CORNER, FACE_HIGH, HUMP = 0.763, 0.843, 0.898, 1.080, 1.116  # heights: of the lowest paint, and of the black face
HUMP_LOW, HUMP_WIDE = 0.402, 0.349  # how far the hump in its upper edge reaches to each side, at its foot and at its top


CREASE = NOSE_WIDE - NOSE_ROUND + 0.045  # where the black face bends sharply, along the skin
PLATE = [(0.488, 0.854), (0.640, 0.854), (0.704, 0.905), (0.704, 1.0635), (0.488, 1.0635)]  # the sunk plate round each headlamp


def creased(back):
    """The front as the black face has it: its corner is not round but a slope and then a sharp bend."""
    smooth, start, end = front(back), NOSE_WIDE - NOSE_ROUND, NOSE_WIDE - NOSE_ROUND + NOSE_ROUND * np.pi / 2

    def skin(uv):
        s, z = np.abs(uv[:, 0]), uv[:, 1]
        here = smooth(np.stack([s, z], 1))
        for a, b in ((start, CREASE), (CREASE, end)):
            part = ((s - a) / (b - a))[:, None]
            here = np.where((part > 0) & (part < 1), smooth(np.stack([np.full(len(s), a), z], 1)) * (1 - part) + smooth(np.stack([np.full(len(s), b), z], 1)) * part, here)
        return here * np.stack([np.sign(uv[:, 0]), np.ones(len(s)), np.ones(len(s))], 1)
    return skin


def face(name):
    wide = NOSE_WIDE - NOSE_ROUND + NOSE_ROUND * np.pi / 2  # along the skin to where the wing begins
    low = [(-0.655, FACE_LOW), (0.655, FACE_LOW), (wide - 0.004, FACE_CORNER)]
    black = rounded([*low, (wide - 0.004, FACE_HIGH), (HUMP_LOW, FACE_HIGH), (HUMP_WIDE, HUMP), (-HUMP_WIDE, HUMP), (-HUMP_LOW, FACE_HIGH), (0.004 - wide, FACE_HIGH), (0.004 - wide, FACE_CORNER)], [0.05, 0.05, 0.02, 0.01, 0.015, 0.02, 0.02, 0.015, 0.01, 0.02])
    end = wide - 0.003
    line = rounded([(-end, CHIN + 0.013), (-0.60, CHIN + 0.004), (0, CHIN), (0.60, CHIN + 0.004), (end, CHIN + 0.013), (end, FACE_CORNER), (0.655, FACE_LOW), (-0.655, FACE_LOW), (-end, FACE_CORNER)], [0.01, 0.4, 0.4, 0.4, 0.01, 0.004, 0.05, 0.05, 0.004], 0.02)
    slots = [rounded(p, 0.008) for p in ([(-0.382, 0.790), (-0.152, 0.790), (-0.152, 0.827), (-0.404, 0.827)], [(-0.132, 0.790), (0.132, 0.790), (0.132, 0.827), (-0.132, 0.827)], [(0.152, 0.790), (0.382, 0.790), (0.404, 0.827), (0.152, 0.827)])]
    panel("chin", "paint", front(), grown(line, -GAP), AHEAD, slots, cell=0.02)
    net = rounded([(-0.425, 0.878), (0.425, 0.878), (0.425, 1.056), (-0.425, 1.056)], 0.014)
    plate = rounded(PLATE, 0.006)
    crease = [((s * CREASE, 0.86), (s * CREASE, FACE_HIGH)) for s in (1, -1)]
    panel("face", "black plastic", creased(-0.004), grown(black, -0.001), AHEAD, [net, plate, plate * (-1, 1)], roll=0.003, deep=0.05, cell=0.02, folds=crease)
    panel("lamp plate", "black plastic", creased(-0.0005), grown(plate, 0.004), AHEAD, [circle((EYE, EYE_HIGH), HOLE)], roll=0.0015, deep=0.05, cell=0.02, mirror=True)
    panel("strip in the hump", "gloss black", front(-0.006), rounded([(-0.372, 1.076), (0.372, 1.076), (0.330, 1.105), (-0.330, 1.105)], 0.008), AHEAD, roll=0.002)
    panel("behind the face", "dark", front(0.075), rounded([(-0.68, 0.77), (0.68, 0.77), (0.68, 1.07), (-0.68, 1.07)], 0.01), AHEAD)
    for k in range(5):
        box("radiator rib", "dark metal", (-0.40, NOSE + 0.058, 0.885 + 0.034 * k), (0.40, NOSE + 0.066, 0.893 + 0.034 * k), 0.002)
    for s in (1, -1):  # the net: flat diamonds
        for k in range(-7, 8):
            mid = k * 0.094
            t = np.linspace(-1, 1, 60)[:, None]
            line = np.array([mid, 0.967]) + t * (s * 0.169, 0.094)
            line = line[np.abs(line[:, 0]) < 0.430]
            if len(line) > 3:
                sweep("net", "gloss black", front(0.010)(line), [(-0.0042, -0.007), (0.0042, -0.007), (0.0030, 0.007), (-0.0030, 0.007)], AHEAD)
    box("camera", "black plastic", (-0.081, NOSE + 0.004, 0.882), (0.081, NOSE + 0.04, 0.941), 0.008)
    wedge("post by the net", "black plastic", [(x, -0.702, z) for x, z in ((0.432, 0.906), (0.471, 0.906), (0.471, 1.033), (0.432, 1.033))], [(x, -0.655, z) for x, z in ((0.406, 0.862), (0.483, 0.862), (0.483, 1.054), (0.409, 1.054))], mirror=True)
    if name:
        letters(name)
    for s in (1, -1):
        headlamp(s)


def letters(name):
    word(name, 0.066, (0, NOSE - 0.002, 0.970))
