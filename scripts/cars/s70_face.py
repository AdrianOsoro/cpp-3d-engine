"""The upright face of the 70 series' nose: the painted chin with its slots, the black frame with the net, and the round headlamps."""
import numpy as np

from lettering import word
from panels import box, circle, grown, panel, rounded, sweep, turned
from s70_skin import GAP, NOSE, NOSE_ROUND, NOSE_WIDE, front

AHEAD = (0, -1, 0)
CHIN, FACE_LOW, FACE_CORNER, FACE_HIGH, HUMP = 0.763, 0.843, 0.898, 1.080, 1.116  # heights: of the lowest paint, and of the black face
HUMP_LOW, HUMP_WIDE = 0.402, 0.349  # how far the hump in its upper edge reaches to each side, at its foot and at its top
EYE, EYE_HIGH, EYE_SIZE = 0.593, 0.960, 1.13  # the headlamps: where, and how much larger than drawn below


def face(name):
    wide = NOSE_WIDE - NOSE_ROUND + NOSE_ROUND * np.pi / 2  # along the skin to where the wing begins
    low = [(-0.655, FACE_LOW), (0.655, FACE_LOW), (wide - 0.004, FACE_CORNER)]
    black = rounded([*low, (wide - 0.004, FACE_HIGH), (HUMP_LOW, FACE_HIGH), (HUMP_WIDE, HUMP), (-HUMP_WIDE, HUMP), (-HUMP_LOW, FACE_HIGH), (0.004 - wide, FACE_HIGH), (0.004 - wide, FACE_CORNER)], [0.05, 0.05, 0.02, 0.01, 0.015, 0.02, 0.02, 0.015, 0.01, 0.02])
    end = wide - 0.003
    line = rounded([(-end, CHIN + 0.013), (-0.60, CHIN + 0.004), (0, CHIN), (0.60, CHIN + 0.004), (end, CHIN + 0.013), (end, FACE_CORNER), (0.655, FACE_LOW), (-0.655, FACE_LOW), (-end, FACE_CORNER)], [0.01, 0.4, 0.4, 0.4, 0.01, 0.004, 0.05, 0.05, 0.004], 0.02)
    slots = [rounded(p, 0.008) for p in ([(-0.382, 0.790), (-0.152, 0.790), (-0.152, 0.827), (-0.404, 0.827)], [(-0.132, 0.790), (0.132, 0.790), (0.132, 0.827), (-0.132, 0.827)], [(0.152, 0.790), (0.382, 0.790), (0.404, 0.827), (0.152, 0.827)])]
    panel("chin", "paint", front(), grown(line, -GAP), AHEAD, slots, cell=0.02)
    net = rounded([(-0.425, 0.878), (0.425, 0.878), (0.425, 1.056), (-0.425, 1.056)], 0.014)
    eyes = [circle((s * EYE, EYE_HIGH), 0.091 * EYE_SIZE) for s in (1, -1)]
    panel("face", "black plastic", front(-0.004), grown(black, -0.001), AHEAD, [net, *eyes], roll=0.006, deep=0.05, cell=0.02)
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
    posts = rounded([(0.420, 0.866), (0.488, 0.866), (0.486, 1.066), (0.420, 1.066)], 0.008)
    panel("post by the net", "black plastic", front(-0.022), posts, AHEAD, roll=0.007, deep=0.03, mirror=True)
    if name:
        letters(name)
    for s in (1, -1):
        headlamp(s)


def letters(name):
    word(name, 0.066, (0, NOSE - 0.002, 0.970))


def headlamp(s):
    def lathe(name, stuff, at, profile, points, **more):
        turned(name, stuff, at, AHEAD, [(a, EYE_SIZE * r) for a, r in profile], points, **more)

    at = front(0.004)(np.array([(s * EYE, EYE_HIGH)]))[0]
    lathe("lamp rim", "gloss black", at, [(-0.02, 0.0915), (0.012, 0.0915), (0.016, 0.0885), (0.010, 0.0855), (-0.004, 0.0845)], 72)

    def facets(t, along, radius):
        return radius * (1 + 0.018 * np.abs(np.sin(10 * t))) if -0.05 < along < -0.012 else np.full(len(t), radius)

    lathe("lamp bowl", "lamp bowl", at, [(-0.004, 0.0845), (-0.012, 0.083), (-0.028, 0.072), (-0.040, 0.056), (-0.048, 0.034), (-0.050, 0.0)], 80, wavy=facets)
    for k in range(12):  # the lights of the day: a broken ring
        t = np.linspace(k * np.pi / 6 + 0.05, (k + 1) * np.pi / 6 - 0.05, 7)
        path = at + np.stack([0.087 * np.cos(t), np.full(7, -0.002), 0.087 * np.sin(t)], 1)
        sweep("day light", "day light", path, [(-0.006, -0.004), (0.006, -0.004), (0.006, 0.004), (-0.006, 0.004)], AHEAD)
    box("lamp shelf", "gloss black", at + (-0.072, 0.004, -0.004), at + (0.072, 0.045, 0.004), 0.002)
    lathe("lamp eye", "chrome", at + (0, 0, 0.034), [(-0.045, 0.030), (-0.012, 0.028), (-0.010, 0.024), (-0.014, 0.023)], 40)
    lathe("lamp lens", "lens", at + (0, 0, 0.034), [(-0.016, 0.0235), (-0.008, 0.019), (-0.003, 0.010), (-0.002, 0.0)], 32)
    lathe("lamp cover", "clear", at, [(0.010, 0.0870), (0.016, 0.082), (0.023, 0.060), (0.027, 0.030), (0.028, 0.0)], 72)
