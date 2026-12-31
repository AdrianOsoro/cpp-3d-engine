"""The wheel of the rounder ute's successor: glossy black, six pairs of spokes, and round the outer end of each pair a tip that was turned bright. Measured from a
photograph taken straight at it, with its six parts laid over one another. Lines are (outwards, aside) in shares of the radius of the bright edge; `far` is always the
way outwards, along the middle of a pair or of the gap between two pairs."""
import numpy as np

from panels import circle, grown, panel, rounded, turned
from wheels import arc, turned_by, tyre_on_rim, with_other_half

WINDOW = [(0.400, 0.043), (0.720, 0.080), (0.845, 0.094)]  # what one sees through, within a pair
NOOK = [(0.415, 0.006), (0.565, 0.060), (0.610, 0.060), (0.690, 0.036)]  # and between two pairs
TIP = [(0.712, 0.163), (0.640, 0.306), (0.903, 0.414)]  # the bright tip: its inner corner, its lowest one, and where it reaches the rim
WITHIN = [(0.930, 0.104), (0.940, 0.088)]
POCKET = [(0.342, 0.022), (0.400, 0.056), (0.520, 0.107), (0.606, 0.128), (0.700, 0.062), (0.958, 0.090)]  # between two pairs the metal lies deep
FRAME = [(0.374, 0.050), (0.710, 0.113), (0.922, 0.102), (0.936, 0.080)]  # and less so round the window
NUTS = 0.0699


def twin_spokes(at, side_, tyre, wide, rim):
    out, big = (side_, 0, 0), 0.985 * rim
    disc, face_at = tyre_on_rim(at, side_, tyre, wide, rim, road=True, lip=None)

    def spokes(uv):  # they slope down towards the hub
        places = disc(uv)
        places[:, 0] -= side_ * 0.016 * np.clip((0.62 - np.linalg.norm(uv, axis=1) / big) / 0.34, 0, 1) ** 1.5
        return places

    pockets = []
    for k in range(6):
        here, between = turned_by(k * np.pi / 3), turned_by((k + 0.5) * np.pi / 3)
        window = rounded(with_other_half(WINDOW) * big, [0.004, 0.02, 0.005, 0.005, 0.02, 0.004], 0.008) @ here
        nook = rounded(with_other_half(NOOK) * big, [0.001, 0.010, 0.010, 0.004, 0.004, 0.010, 0.010, 0.001], 0.008) @ between
        frame = rounded(with_other_half(FRAME) * big, [0.004, 0.02, 0.004, 0.003, 0.003, 0.004, 0.02, 0.004], 0.008) @ here
        pocket = rounded(with_other_half(POCKET) * big, [0.004, 0.01, 0.02, 0.006, 0.003, 0.001, 0.001, 0.003, 0.006, 0.02, 0.01, 0.004], 0.008) @ between
        pockets += [frame, pocket]
        for edge, hole, sunk in ((frame, window, 0.009), (pocket, nook, 0.018)):
            panel("rim pocket", "gloss black", spokes, grown(edge, 0.001), out, [hole], roll=0.0015, deep=0.028, sunk=sunk, cell=0.014)
        half = [*TIP, *arc(0.997, 0.420, 7)]
        whole = np.array(with_other_half(half))
        inner = np.array(with_other_half(WITHIN))[::-1]
        line = np.concatenate([whole, inner]) * big
        radii = [0.003, 0.003, 0.001, *[0.0] * (len(whole) - 6), 0.001, 0.003, 0.003, 0.004, 0.003, 0.003, 0.004]
        panel("rim tip", "machined", disc, rounded(line, radii, 0.012) @ here, out, roll=0.0010, deep=0.012, sunk=-0.0016, cell=0.014)
    panel("rim face", "gloss black", spokes, circle((0, 0), 0.985 * rim, 140), out, pockets, roll=0.0022, deep=0.020, cell=0.012)
    low = face_at - 0.030
    turned("hub", "gloss black", at, out, [(low - 0.03, 0.050), (low + 0.006, 0.050), (low + 0.010, 0.047), (low + 0.010, 0.0)], 60)
    turned("hub ring", "chrome", at, out, [(low, 0.0465), (low + 0.013, 0.0455), (low + 0.0165, 0.0420), (low + 0.0165, 0.0350), (low + 0.013, 0.0335), (low + 0.008, 0.0335)], 60)
    for k in range(6):
        a = k * np.pi / 3
        nut = np.asarray(at) + (side_ * low, NUTS * np.cos(a), NUTS * np.sin(a))
        turned("nut seat", "gloss black", nut, out, [(-0.02, 0.0200), (0.002, 0.0195), (0.003, 0.0180), (0.0, 0.0165), (0.0, 0.0)], 24)
        turned("nut flange", "chrome", nut, out, [(-0.004, 0.0170), (0.004, 0.0168), (0.006, 0.0140), (0.006, 0.0)], 30)
        turned("wheel nut", "chrome", nut, out, [(0.004, 0.0122), (0.018, 0.0118), (0.0215, 0.0090), (0.0225, 0.0)], 6)
