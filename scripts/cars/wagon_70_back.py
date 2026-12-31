"""The back of the 70 series' wagon: two doors of unequal width, the spare wheel on the wide one, the lamps, and a bumper with bright parts and a step.
Measured on a photograph of an Australian car, taken straight from behind."""
import numpy as np

from panels import box, grown, panel, ring, rounded, sweep, turned
from cabin import window
from s70_body import TYRE, WIDE
from s70_skin import GAP, LEFT, half_wide
from wheels import five_windows, hung

BACK, ROUND = 3.80, 0.07  # y of the back doors; radius of the corners between side and back
SPLIT = 0.137  # x of the line between the doors
FOOT = 0.700  # where the doors end and the bumper begins
HINDWARDS = (0, 1, 0)


def leans(z):  # above the belt the back leans forward
    return 0.085 * (np.sqrt((z - 1.27) ** 2 + 0.02 ** 2) + z - 1.27)


def quarter(uv):  # like side(), but round the corner to the back
    u, z = uv[:, 0], uv[:, 1]
    turn = np.clip((u - (BACK - ROUND)) / ROUND, 0, np.pi / 2)
    beyond = np.maximum(u - (BACK - ROUND) - ROUND * np.pi / 2, 0)
    y = np.where(turn > 0, BACK - ROUND + ROUND * np.sin(turn), u)
    return np.stack([half_wide(z) - ROUND * (1 - np.cos(turn)) - beyond, y - leans(z) * np.clip((u - 2.9) / (BACK - 2.9), 0, 1), z], 1)


def back(uv):  # (x, z)
    x, z = uv[:, 0], uv[:, 1]
    bend = lambda at: 0.006 / (1 + np.exp((z - at) / 0.004))  # noqa: E731
    return np.stack([x, BACK - leans(z) - 0.012 * (x / 0.7) ** 2 + bend(1.298) + bend(1.180), z], 1)


def back_doors():
    edge = lambda z: float(half_wide(z)) - ROUND + 0.006  # noqa: E731
    low, high = 0.565, 1.850
    zs = np.concatenate([np.linspace(low, 1.25, 8), np.linspace(1.29, high, 8)])
    outer = [(min(edge(z), 0.768), z) for z in zs]
    for name, b, near in (("left", 1, SPLIT + 0.034), ("right", -1, SPLIT - 0.013)):
        line = np.array([(SPLIT, low), *[(b * x, z) for x, z in outer], (SPLIT, high)])
        line = rounded(line, [0.012, 0.03, *[1.0] * (len(outer) - 2), 0.04, 0.012], 0.03)
        hole = rounded([(near, 1.319), (b * 0.675, 1.319), (b * 0.594, 1.806), (near, 1.806)], 0.022)
        panel(name + " back door", "paint", back, grown(line, -GAP), HINDWARDS, [hole], cell=0.03, creases=(1.180, 1.298))
        window(name + " back window", back, hole, HINDWARDS, clear="glass", frame=0.022)
        for z in (0.825, 1.203):
            box("back hinge", "black plastic", (b * 0.742 - 0.012, BACK - 0.030, z - 0.054), (b * 0.742 + 0.012, BACK + 0.016, z + 0.054), 0.006)
            box("back hinge pin", "alloy", (b * 0.726 - 0.004, BACK - 0.030, z - 0.028), (b * 0.726 + 0.004, BACK + 0.012, z + 0.028), 0.002)
    on_the_narrow_door()
    line = rounded([(-0.60, high - 0.004), (0.60, high - 0.004), (0.585, 1.900), (-0.585, 1.900)], 0.005)
    panel("over the back doors", "paint", back, line, HINDWARDS, roll=0.002, sunk=0.012)
    # High up, the third brake lamp.
    box("high lamp", "gloss black", (-0.260, 3.630, 1.868), (0.260, 3.728, 1.908), 0.012)
    box("high lamp glass", "dark red lamp", (-0.205, 3.715, 1.879), (0.205, 3.7325, 1.897), 0.006)


def on_the_narrow_door():
    """Handle, lock, the garnish with the lamps for the plate, the plate."""
    at = lambda x, z: back(np.array([[x, z]]))[0]  # noqa: E731
    box("back handle frame", "chrome", at(0.199, 1.216) + (0, -0.010, 0), at(0.366, 1.258) + (0, 0.010, 0), 0.006)
    box("back handle", "chrome", at(0.232, 1.220) + (0, 0.006, 0), at(0.335, 1.246) + (0, 0.020, 0), 0.005)
    box("back handle gap", "dark", at(0.228, 1.2175) + (0, 0.004, 0), at(0.339, 1.2215) + (0, 0.0145, 0), 0.001)
    turned("back lock", "chrome", at(0.257, 1.143), HINDWARDS, [(0, 0.015), (0.004, 0.015), (0.006, 0.012), (0.006, 0.0)], 24)
    flat = lambda xz: np.column_stack([xz[:, 0], np.full(len(xz), BACK + 0.046), xz[:, 1]])  # noqa: E731
    whole = rounded([(0.238, 1.006), (0.616, 1.006), (0.616, 1.050), (0.578, 1.081), (0.276, 1.081), (0.238, 1.050)], 0.008)
    panel("garnish", "gloss black", flat, whole, HINDWARDS, roll=0.008, deep=0.045)
    panel("garnish's bright part", "chrome", flat, rounded([(0.286, 1.010), (0.570, 1.010), (0.570, 1.076), (0.286, 1.076)], 0.006), HINDWARDS, roll=0.004, sunk=-0.003, deep=0.010)
    panel("garnish's field", "gloss black", flat, rounded([(0.300, 1.019), (0.556, 1.019), (0.556, 1.049), (0.300, 1.049)], 0.004), HINDWARDS, roll=0.001, sunk=-0.0045, deep=0.004)
    box("back camera", "gloss black", (0.408, BACK + 0.010, 0.990), (0.446, BACK + 0.036, 1.008), 0.005)
    box("rear plate", "plate", (0.244, BACK + 0.012, 0.834), (0.616, BACK + 0.020, 0.968), 0.003)


def spare_wheel():
    """On the wide door, over the foot of its window."""
    at = np.array([-0.275, BACK + 0.178, 1.095])
    hung(at, lambda: five_windows(np.zeros(3), 1, TYRE, WIDE))
    turned("spare carrier", "dark metal", (at[0], BACK - 0.005, at[2]), HINDWARDS, [(0, 0.150), (0.030, 0.150), (0.045, 0.095), (0.150, 0.095), (0.150, 0.0)], 48)
    for x, z in ((-0.085, -0.17), (0.085, -0.17), (-0.085, 0.10), (0.085, 0.10)):
        box("spare foot", "dark metal", (at[0] + x - 0.03, BACK - 0.005, at[2] + z - 0.035), (at[0] + x + 0.03, BACK + 0.030, at[2] + z + 0.035), 0.006)


def lamps():
    """Red, and at their foot white; the indicators are in the bumper."""
    far, near = BACK - ROUND + ROUND * np.pi / 2 + 0.030, BACK - 0.105
    whole = rounded([(near, 0.712), (far, 0.712), (far, 1.069), (near + 0.055, 1.069), (near, 1.022)], [0.02, 0.008, 0.008, 0.02, 0.02])
    panel("lamp frame", "black plastic", quarter, grown(whole, 0.005), LEFT, roll=0.003, deep=0.02, sunk=-0.003, cell=0.012, mirror=True)
    for name, stuff, a, b in (("white", "white lamp", 0.712, 0.787), ("low", "red lamp", 0.790, 0.855), ("high", "red lamp", 0.857, 1.069)):
        cut = [(p[0], np.clip(p[1], a, b)) for p in whole]
        cut = np.array([p for i, p in enumerate(cut) if np.linalg.norm(np.subtract(p, cut[i - 1])) > 1e-4])
        panel("tail lamp " + name, stuff, quarter, cut, LEFT, roll=0.0045, deep=0.02, sunk=-0.018, cell=0.012, mirror=True)
    for z in (0.728, 1.047):
        place = quarter(np.array([[far - 0.022, z]]))[0] + (0, 0.0185, 0)
        turned("tail lamp screw", "satin", place, HINDWARDS, [(-0.002, 0.005), (0.0015, 0.005), (0.0015, 0.0)], 12, True)


def bumper():
    """Two ends that reach round to the wheels, bright beside the middle, and in the middle a deep part with a step."""
    last = 3.930
    line = np.array([(0.875, 3.235), (0.895, 3.32), (0.895, 3.70), (0.880, 3.82), (0.815, 3.905), (0.70, last), (0.55, last + 0.003), (0.310, last + 0.004)])
    dense = np.concatenate([[p + (q - p) * k / 4 for k in range(4)] for p, q in zip(line, line[1:])] + [[line[-1]]])
    for _ in range(4):
        dense[1:-1] = (dense[:-2] + 2 * dense[1:-1] + dense[2:]) / 4
    path = np.column_stack([dense, np.full(len(dense), 0.590)])
    sweep("rear bumper", "black plastic", path, [(0.0, -0.105), (-0.018, -0.120), (-0.135, -0.120), (-0.135, 0.108), (-0.020, 0.108), (-0.006, 0.102), (0.0, 0.088)], mirror=True)
    box("bumper deck", "black plastic", (-0.80, BACK - 0.10, 0.655), (0.80, BACK + 0.055, 0.688), 0.008)
    skin = lambda uv: np.column_stack([uv[:, 0], np.interp(uv[:, 0], dense[::-1, 0], dense[::-1, 1]), uv[:, 1]])  # noqa: E731
    frame = rounded([(0.468, 0.517), (0.700, 0.517), (0.700, 0.624), (0.468, 0.624)], 0.014)
    bright = rounded([(0.348, 0.482), (0.738, 0.488), (0.738, 0.692), (0.348, 0.692)], 0.006)
    panel("bright bumper", "chrome", skin, bright, HINDWARDS, [frame], roll=0.006, deep=0.030, sunk=-0.008, cell=0.02, mirror=True)
    panel("bumper lamp frame", "black plastic", skin, grown(frame, -0.001), HINDWARDS, [grown(frame, -0.011)], roll=0.003, sunk=-0.013, mirror=True)
    for stuff, a, b in (("red lamp", 0.480, 0.583), ("amber", 0.585, 0.688)):
        panel("bumper lamp", stuff, skin, rounded([(a, 0.526), (b, 0.526), (b, 0.612), (a, 0.612)], 0.006), HINDWARDS, roll=0.004, deep=0.02, sunk=-0.010, mirror=True)
    for side in (1, -1):  # reflectors on the black ends
        look = np.array([side * 0.62, 0.78, 0])
        spot = np.array([side * 0.812, 3.905, 0.578])
        turned("reflector rim", "black plastic", spot, look, [(-0.02, 0.036), (0.006, 0.036), (0.009, 0.033), (0.007, 0.030)], 36)
        turned("reflector", "red lamp", spot, look, [(0.004, 0.030), (0.009, 0.027), (0.010, 0.0)], 32)
    # The middle: two uprights, a plate with holes, a step of aluminium.
    for x in (0.328, -0.328):
        box("bumper upright", "black plastic", (x - 0.020, BACK + 0.02, 0.482), (x + 0.020, last + 0.016, 0.694), 0.010)
    box("bumper middle", "black plastic", (-0.32, BACK + 0.005, 0.500), (0.32, BACK + 0.060, 0.690), 0.010)
    for x, z, size in ((0.285, 0.610, 0.017), (0.185, 0.612, 0.018), (0.145, 0.612, 0.008), (0.045, 0.626, 0.007), (0.045, 0.580, 0.007)):
        for side in (1, -1):
            turned("bumper hole", "dark", (side * x, BACK + 0.0605, z), HINDWARDS, [(0, size), (0.0008, size), (0.0008, 0)], 24)
    box("back step", "alloy", (-0.309, BACK + 0.045, 0.503), (0.309, last + 0.004, 0.543), 0.006)
    for k in range(5):
        box("back step rib", "alloy", (-0.300, BACK + 0.062 + 0.014 * k, 0.541), (0.300, BACK + 0.069 + 0.014 * k, 0.5455), 0.0015)
    box("tow hitch", "black plastic", (-0.048, BACK - 0.10, 0.330), (0.048, last - 0.010, 0.420), 0.008)
    box("tow hitch cap", "gloss black", (-0.036, last - 0.016, 0.342), (0.036, last - 0.004, 0.408), 0.006)
    sweep("tow pin", "chrome", [(-0.075, last - 0.05, 0.372), (0.075, last - 0.05, 0.372)], ring(0.007, 10))
