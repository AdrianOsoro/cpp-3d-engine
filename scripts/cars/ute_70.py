"""A big square Japanese four-wheel drive with four doors and an alloy tray, as farms and mines in Australia drive them. Built from its outer measurements
and from what photographs show; no part of it is taken from anybody's model, and it wears no maker's name or sign.

  blender -b --factory-startup -P scripts/cars/ute_70.py -- FOLDER [colour=0.80,0.80,0.77] [picture=1]

Makes FOLDER/ute_70.glb, for scripts/prepare_car.py. y is counted from the front axle, z from the road.
Measures: 3.18 m between the axles, 1.555 and 1.46 m between the wheels, 1.945 m high, tyres 265/70 R16."""
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from panels import box, circle, grown, material, panel, ring, rounded, sweep, turned  # noqa: E402

words = sys.argv[sys.argv.index("--") + 1:]
FOLDER, MORE = words[0], dict(word.split("=") for word in words[1:])
COLOUR = tuple(float(c) for c in MORE.get("colour", "0.80,0.80,0.77").split(","))
AXLES, TYRE, WIDE = 3.18, 0.389, 0.262
FRONT_TRACK, REAR_TRACK = 1.555, 1.46


def table(knots, soft):
    """A line through the knots with its corners rounded off over about `soft` metres."""
    at, value = np.array(knots, float).T
    fine = np.arange(at[0] - 0.2, at[-1] + 0.2, 0.002)
    line = np.interp(fine, at, value)
    bell = np.exp(-0.5 * (np.arange(-60, 61) * 0.002 / soft) ** 2)
    line = np.convolve(np.pad(line, 60, mode="edge"), bell / bell.sum(), "valid")
    return lambda x: np.interp(x, fine, line)


# The skin -----------------------------------------------------------------------------------------------------------------------------------------------
half_wide = table([(0.40, 0.790), (0.55, 0.812), (0.80, 0.836), (0.965, 0.843), (0.985, 0.843), (1.003, 0.831), (1.12, 0.828), (1.255, 0.815), (1.285, 0.802), (1.80, 0.690), (1.95, 0.655)], 0.007)
edge_high = table([(-0.80, 1.150), (-0.60, 1.170), (0, 1.225), (0.60, 1.262), (0.9, 1.275)], 0.05)  # where bonnet and wing meet
CORNER, TOP = 0.085, 0.05  # radii: of the nose seen from above, of the wings' upper edge
NOSE, CAB_BACK = -0.70, 2.77


def narrower(y):  # the nose is a little narrower than the doors
    return 0.045 * np.clip((0.25 - y) / 0.95, 0, 1) ** 2


def side(uv):  # (y, z)
    y, z = uv[:, 0], uv[:, 1]
    return np.stack([half_wide(z) - narrower(y), y, z], 1)


def wing(uv):  # like side(), but round over the top (v goes on along the skin) and round the nose (so does u)
    u, v = uv[:, 0], uv[:, 1]
    turn = np.clip((NOSE + CORNER - u) / CORNER, 0, np.pi / 2)
    beyond = np.maximum(NOSE + CORNER - CORNER * np.pi / 2 - u, 0)
    y = np.where(turn > 0, NOSE + CORNER - CORNER * np.sin(turn), u)
    begins = edge_high(y) - TOP
    lean = np.clip((v - begins) / TOP, 0, np.pi / 2)
    z = np.where(lean > 0, begins + TOP * np.sin(lean), v)
    x = half_wide(np.minimum(v, begins)) - narrower(y) - TOP * (1 - np.cos(lean)) - CORNER * (1 - np.cos(turn)) - beyond
    return np.stack([x - np.maximum(v - begins - TOP * np.pi / 2, 0), y, z], 1)


def wing_edge(y):
    return half_wide(edge_high(y) - TOP) - narrower(y) - TOP


BONNET_ROLL = 0.055


def bonnet(uv):  # (x, y); at the front it rolls over, and y goes on along the skin
    x, v = uv[:, 0], uv[:, 1]
    lip = NOSE + 0.045
    turn = np.clip((lip - v) / BONNET_ROLL, 0, 1.35)
    y = np.where(turn > 0, lip - BONNET_ROLL * np.sin(turn), v)
    across = np.abs(x) / wing_edge(y)
    raised = 0.44 + 0.10 * np.clip((y + 0.7) / 1.3, 0, 1)  # the middle is a flat field that grows wider to the back
    step = 1 / (1 + np.exp((np.abs(x) - raised) / 0.011))
    high = edge_high(y) + 0.022 * (1 - across ** 2) + 0.017 * step * np.clip((y + 0.66) / 0.25, 0, 1)
    dent = np.exp(-((np.abs(x) - 0.20) / 0.05) ** 2) * 0.006 * np.clip((y + 0.5) / 0.4, 0, 1)
    return np.stack([x, y, high - dent - BONNET_ROLL * (1 - np.cos(turn))], 1)


def face(back=0.0):  # (x, z): the upright front between the wings
    return lambda uv: np.stack([uv[:, 0], NOSE - 0.012 + back + 0.030 * (uv[:, 0] / 0.7) ** 2, uv[:, 1]], 1)


SCREEN_LOW, SCREEN_HIGH = np.array([0.63, 1.285]), np.array([1.135, 1.835])  # y, z


def screen(uv):  # (x, 0 to 1 upwards)
    at = SCREEN_LOW + uv[:, 1:] * (SCREEN_HIGH - SCREEN_LOW)
    return np.stack([uv[:, 0], at[:, 0] + 0.045 * (uv[:, 0] / 0.7) ** 2, at[:, 1]], 1)


def roof(uv):  # (x, y), both go on along the skin where it rolls over
    x, y = uv[:, 0], uv[:, 1]
    rim, r = 0.615, 0.075
    turn = np.clip((np.abs(x) - rim) / r, 0, 1.4)
    out = np.where(turn > 0, rim + r * np.sin(turn), np.abs(x))
    high = 1.925 - 0.018 * (np.minimum(np.abs(x), rim) / rim) ** 2 - r * (1 - np.cos(turn))
    high -= 0.066 * np.clip((1.42 - y) / 0.30, 0, 1) ** 2 + 0.050 * np.clip((y - 2.52) / 0.27, 0, 1) ** 2
    ribs = sum(np.exp(-((np.abs(x) - a) / 0.012) ** 2) for a in (0.12, 0.36)) * 0.005 * np.clip((y - 1.45) / 0.1, 0, 1) * np.clip((2.6 - y) / 0.1, 0, 1)
    return np.stack([out * np.sign(x), y, high + ribs], 1)


def rear_corner(uv):  # like side(), but round the cab's back
    u, z = uv[:, 0], uv[:, 1]
    r = 0.07
    turn = np.clip((u - (CAB_BACK - r)) / r, 0, np.pi / 2)
    beyond = np.maximum(u - (CAB_BACK - r) - r * np.pi / 2, 0)
    y = np.where(turn > 0, CAB_BACK - r + r * np.sin(turn), u)
    return np.stack([half_wide(z) - r * (1 - np.cos(turn)) - beyond, y, z], 1)


def back_wall(uv):  # (x, z)
    ribs = 0.006 * np.exp(-(((uv[:, 1] - 1.08) / 0.03) ** 2)) + 0.006 * np.exp(-(((uv[:, 1] - 0.95) / 0.03) ** 2))
    return np.stack([uv[:, 0], CAB_BACK + 0.001 + ribs, uv[:, 1]], 1)


# The parts ----------------------------------------------------------------------------------------------------------------------------------------------
LEFT = (1, 0, 0)
GAP = 0.0028  # each panel ends this far before the line between two
ARCH = [(0.50, 0.47), (0.44, 0.70), (0.27, 0.865), (-0.24, 0.865), (-0.38, 0.74), (-0.42, 0.60)]


def window(name, skin, hole, facing, mirror=False, clear="glass", frame=0.016, lies=0.012):
    """Rubber round the hole, and the pane in it."""
    panel(name + " rubber", "black rubber", skin, grown(hole, 0.004), facing, [grown(hole, -frame)], roll=0.004, deep=0.012, sunk=0.004, mirror=mirror)
    panel(name + " pane", clear, skin, grown(hole, -frame + 0.004), facing, roll=0.001, deep=0.003, sunk=lies, mirror=mirror)


def doors():
    slope = (SCREEN_HIGH - SCREEN_LOW) / (SCREEN_HIGH - SCREEN_LOW)[1]
    lean = lambda z, off: SCREEN_LOW[0] + slope[0] * (z - SCREEN_LOW[1]) + off  # noqa: E731
    front = rounded([(0.705, 0.475), (1.742, 0.475), (1.742, 1.815), (lean(1.815, 0.125), 1.815), (lean(1.30, 0.10), 1.30), (0.705, 1.265)], [0.05, 0.03, 0.03, 0.06, 0.05, 0.012])
    rear = rounded([(1.742, 0.475), (2.16, 0.475), (2.33, 0.74), (2.50, 0.93), (2.615, 1.02), (2.615, 1.815), (1.742, 1.815)], [0.03, 0.10, 0.25, 0.12, 0.05, 0.05, 0.03])
    front_glass = rounded([(lean(1.30, 0.175), 1.300), (1.665, 1.300), (1.665, 1.755), (lean(1.755, 0.16), 1.755)], [0.025, 0.03, 0.035, 0.05])
    rear_glass = rounded([(1.815, 1.300), (2.545, 1.300), (2.520, 1.755), (1.815, 1.755)], [0.03, 0.05, 0.05, 0.035])
    for name, line, hole in (("front door", front, front_glass), ("rear door", rear, rear_glass)):
        panel(name, "paint", side, grown(line, -GAP), LEFT, [hole], mirror=True)
        window(name, side, hole, LEFT, True, "dark glass" if name == "rear door" else "glass")
    box("rear window bar", "black rubber", (0.735, 2.265, 1.31), (0.762, 2.285, 1.75), 0.003, True, (12, "Y"))
    for y in (1.58, 2.46):  # handles in their hollows
        panel("handle hollow", "black plastic", side, rounded([(y - 0.075, 1.085), (y + 0.065, 1.085), (y + 0.065, 1.135), (y - 0.075, 1.135)], 0.012), LEFT, roll=0.002, sunk=-0.0015, mirror=True)
        box("handle", "chrome", (0.829, y - 0.062, 1.100), (0.848, y + 0.052, 1.128), 0.006, True)
    turned("lock", "chrome", (0.826, 1.50, 1.165), LEFT, [(0, 0.011), (0.004, 0.011), (0.006, 0.009), (0.006, 0)], 20, True)


def nose():
    # The wing: from the door round the nose, with the wheel cut out of it.
    front = NOSE + CORNER - CORNER * np.pi / 2
    top = lambda y: edge_high(y) - TOP + TOP * np.pi / 2 - 0.006  # noqa: E731
    upper = [(y, top(max(y, NOSE))) for y in np.linspace(0.70, front - 0.02, 24)]
    line = rounded([(0.70, 0.475), *upper, (front - 0.02, 0.745), (-0.455, 0.745), (-0.42, 0.72), *ARCH[::-1][1:]], [0.03, 0.012, *[0.5] * 22, 0.012, 0.012, 0.02, 0.02, *[0.09] * 4, 0.02])
    lamp = rounded([(-0.755, 0.905), (-0.555, 0.905), (-0.575, 1.075), (-0.755, 1.075)], 0.018)
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, [lamp], mirror=True)
    panel("indicator housing", "black plastic", wing, grown(lamp, -0.003), LEFT, [grown(lamp, -0.022)], roll=0.004, sunk=-0.008, deep=0.03, mirror=True)
    panel("indicator", "amber", wing, grown(lamp, -0.020), LEFT, roll=0.006, sunk=-0.006, mirror=True)
    panel("side lamp", "amber", wing, rounded([(0.545, 0.915), (0.625, 0.915), (0.625, 0.95), (0.545, 0.95)], 0.012), LEFT, roll=0.004, sunk=-0.010, mirror=True)
    # The bonnet.
    ys = np.linspace(0.605, NOSE + 0.045, 20)
    rim = [(wing_edge(y) - 0.002, y) for y in ys] + [(wing_edge(NOSE) - 0.018, NOSE + 0.045 - BONNET_ROLL * 1.30)]
    line = rounded([*rim, *[(-x, y) for x, y in rim[::-1]]], [0.02, *[0.5] * 19, 0.02, 0.02, *[0.5] * 19, 0.02])
    panel("bonnet", "paint", bonnet, grown(line, -GAP), (0, 0, 1), cell=0.03)
    # The face: black, with a net, two round lamps and a painted sill with slots under it.
    ahead = (0, -1, 0)
    black = rounded([(-0.715, 0.850), (0.715, 0.850), (0.715, 1.095), (0.42, 1.100), (0.385, 1.125), (-0.385, 1.125), (-0.42, 1.100), (-0.715, 1.095)], [0.03, 0.03, 0.03, 0.02, 0.02, 0.02, 0.02, 0.03])
    net = rounded([(-0.375, 0.880), (0.375, 0.880), (0.375, 1.085), (-0.375, 1.085)], 0.018)
    eyes = [circle((s * 0.565, 0.972), 0.094) for s in (1, -1)]
    panel("face", "black plastic", face(-0.012), black, ahead, [net, *eyes], roll=0.006, deep=0.05)
    slots = [rounded([(a, 0.782), (a + 0.24, 0.782), (a + 0.24, 0.812), (a, 0.812)], 0.008) for a in (-0.38, -0.12, 0.14)]
    panel("chin", "paint", face(), rounded([(-0.732, 0.745), (0.732, 0.745), (0.732, 0.846), (-0.732, 0.846)], 0.012), ahead, slots)
    panel("behind the face", "dark", face(0.075), rounded([(-0.70, 0.74), (0.70, 0.74), (0.70, 1.12), (-0.70, 1.12)], 0.01), ahead)
    for s in (1, -1):
        for k in range(-7, 8):  # the net: two families of slanting bars
            mid, dx = k * 0.068, 0.13
            ends = np.array([(mid - s * dx, 0.872), (mid + s * dx, 1.093)])
            t = np.linspace(0, 1, 40)[:, None]
            line = ends[0] + (ends[1] - ends[0]) * t
            line = line[np.abs(line[:, 0]) < 0.385]
            if len(line) > 3:
                sweep("net", "gloss black", face(0.004 + 0.003 * s)(line), [(-0.0035, -0.006), (0.0035, -0.006), (0.0035, 0.006), (-0.0035, 0.006)], (0, -1, 0))
        box("post by the net", "black plastic", (0.392, NOSE - 0.045, 0.872), (0.436, NOSE + 0.02, 1.088), 0.008, s > 0) if s > 0 else None
    headlamp()


def headlamp():
    at = np.array([0.565, NOSE + 0.002, 0.972])
    ahead = (0, -1, 0)
    turned("lamp bowl", "chrome", at, ahead, [(0.012, 0.0945), (0.014, 0.090), (0.0, 0.086), (-0.03, 0.070), (-0.048, 0.040), (-0.052, 0.0)], 64, True, lambda t, a, r: r * (1 + 0.012 * np.cos(24 * t)) if -0.04 < a < 0.005 else np.full(len(t), r))
    turned("lamp ring", "day light", at, ahead, [(-0.004, 0.086), (0.012, 0.0845), (0.012, 0.0765), (-0.004, 0.075)], 64, True)
    turned("lamp", "chrome", at, ahead, [(-0.05, 0.036), (0.0, 0.034), (0.004, 0.030), (0.004, 0.026)], 40, True)
    turned("lamp eye", "lamp light", at, ahead, [(0.003, 0.026), (0.010, 0.018), (0.013, 0.0)], 32, True)
    turned("lamp cover", "clear", at, ahead, [(0.010, 0.0915), (0.018, 0.088), (0.026, 0.060), (0.030, 0.030), (0.031, 0.0)], 64, True)


def cab():
    t = np.linspace(0, 1, 12)
    at = SCREEN_LOW + t[:, None] * (SCREEN_HIGH - SCREEN_LOW)
    rim = half_wide(at[:, 1]) - 0.030
    line = rounded([*zip(rim, t), *zip(-rim[::-1], t[::-1])], [0.05, *[1.0] * 10, 0.05, 0.05, *[1.0] * 10, 0.05], 0.05)
    hole = rounded([(rim[0] - 0.050, 0.075), (rim[-1] - 0.045, 0.945), (-rim[-1] + 0.045, 0.945), (-rim[0] + 0.050, 0.075)], [0.05, 0.05, 0.05, 0.05], 0.05)
    ahead = (0, -1, 0.9)
    panel("screen frame", "paint", screen, line, ahead, [hole], cell=0.08)
    panel("screen rubber", "black rubber", screen, grown(hole, 0.006), ahead, [grown(hole, -0.022)], roll=0.003, sunk=-0.002, cell=0.08)
    panel("screen pane", "glass", screen, grown(hole, -0.018), ahead, roll=0.001, deep=0.003, sunk=0.004, cell=0.08)
    # The post beside it, round, up to the roof.
    ends = np.stack([half_wide(at[:, 1]) - 0.027, at[:, 0] + 0.062, at[:, 1]], 1)
    sweep("front post", "paint", ends, ring(0.030, 16), (0, 1, 0), mirror=True)
    for side_ in (0.10, -0.52):  # the wipers rest on the glass
        low, high = screen(np.array([(side_ + 0.30, 0.035), (side_ - 0.18, 0.105)])) + (0, -0.018, 0.014)
        sweep("wiper", "black plastic", [low, (low + high) / 2 + (0, -0.004, 0.004), high], ring(0.006, 8))
        sweep("wiper blade", "black rubber", [high + (0.27, 0.004, -0.012), high, high + (-0.24, 0.006, 0.010)], [(-0.004, -0.012), (0.004, -0.012), (0.006, 0.008), (-0.006, 0.008)])
    panel("cowl", "black plastic", lambda uv: np.stack([uv[:, 0], uv[:, 1], 1.272 + 0.012 * (1 - (uv[:, 0] / 0.75) ** 2) + 0.3 * np.maximum(uv[:, 1] - 0.66, 0)], 1), rounded([(-0.735, 0.612), (0.735, 0.612), (0.735, 0.70), (-0.735, 0.70)], 0.01), (0, 0, 1))
    # Roof, with the rain gutters along it.
    line = rounded([(-0.715, 1.135), (0.715, 1.135), (0.715, 2.785), (-0.715, 2.785)], 0.05)
    panel("roof", "paint", roof, line, (0, 0, 1), cell=0.03)
    ys = np.linspace(1.15, 2.76, 20)
    sweep("gutter", "paint", np.stack([np.full(20, 0.694), ys, 1.836 - 0.045 * np.clip((1.38 - ys) / 0.26, 0, 1) ** 2 - 0.02 * np.clip((ys - 2.6) / 0.2, 0, 1) ** 2], 1), [(-0.010, -0.008), (0.012, -0.008), (0.014, 0.004), (0.010, 0.004), (0.009, -0.003), (-0.010, 0.0)], mirror=True)
    # Behind the doors, round the corner and the back wall with its window.
    line = rounded([(2.165, 0.475), (2.60, 0.475), (2.80, 0.62), (2.80, 1.84), (2.62, 1.84), (2.62, 1.02), (2.505, 0.925), (2.335, 0.735)], [0.10, 0.05, 0.02, 0.012, 0.012, 0.05, 0.12, 0.25])
    panel("rear corner", "paint", rear_corner, grown(line, -GAP), LEFT, mirror=True)
    hole = rounded([(-0.56, 1.33), (0.56, 1.33), (0.50, 1.74), (-0.50, 1.74)], 0.06)
    panel("back wall", "paint", back_wall, rounded([(-0.765, 0.62), (0.765, 0.62), (0.755, 1.28), (0.645, 1.855), (-0.645, 1.855), (-0.755, 1.28)], 0.02), (0, 1, 0), [hole])
    window("back window", back_wall, hole, (0, 1, 0), clear="dark glass")
    # Dark behind all gaps, so that nobody sees through them.
    holes = [rounded([(0.95, 1.285), (1.71, 1.285), (1.71, 1.775), (1.33, 1.775)], 0.03), rounded([(1.78, 1.285), (2.57, 1.285), (2.55, 1.775), (1.78, 1.775)], 0.03)]
    shell = rounded([(0.56, 0.485), (2.18, 0.485), (2.38, 0.72), (2.72, 0.80), (2.72, 1.82), (1.22, 1.82), (0.72, 1.27), (0.56, 1.20)], 0.03)
    panel("liner", "dark", side, shell, LEFT, holes, sunk=0.020, mirror=True)
    panel("liner within", "trim", side, shell, (-1, 0, 0), holes, sunk=-0.024, mirror=True)
    panel("ceiling", "trim light", roof, rounded([(-0.64, 1.20), (0.64, 1.20), (0.64, 2.72), (-0.64, 2.72)], 0.03), (0, 0, -1), sunk=-0.03)


def inside_cab():
    box("floor", "dark", (-0.77, 0.55, 0.47), (0.77, 2.74, 0.56), 0.01)
    box("fire wall", "dark", (-0.76, 0.52, 0.50), (0.76, 0.60, 1.24), 0.01)
    box("dashboard", "trim", (-0.76, 0.66, 1.02), (0.76, 1.00, 1.265), 0.05)
    box("dials", "trim", (-0.58, 0.80, 1.20), (-0.20, 1.02, 1.315), 0.035)
    box("console", "trim", (-0.13, 0.80, 0.55), (0.13, 1.75, 0.86), 0.04)
    for x in (-0.40, 0.40):
        for y, name in ((1.36, "front"), (2.20, "rear")):
            box(name + " seat", "cloth", (x - 0.25, y - 0.27, 0.70), (x + 0.25, y + 0.24, 0.90), 0.06)
            box(name + " back", "cloth", (x - 0.25, y + 0.16, 0.82), (x + 0.25, y + 0.32, 1.44), 0.065, turn=(-11, "X"))
            box(name + " head rest", "cloth", (x - 0.13, y + 0.26, 1.46), (x + 0.13, y + 0.36, 1.63), 0.045, turn=(-8, "X"))
    # The driver sits on the right, as in Australia.
    t = np.linspace(0, 2 * np.pi, 40, endpoint=False)
    lean = np.radians(28)
    wheel = np.array([-0.39, 1.05, 1.20]) + 0.185 * np.stack([np.cos(t), np.sin(t) * np.sin(lean), np.sin(t) * np.cos(lean)], 1)
    sweep("steering wheel", "black plastic", wheel, ring(0.014, 10), (0, -np.cos(lean), np.sin(lean)), True)
    sweep("steering column", "black plastic", [(-0.39, 1.06, 1.20), (-0.39, 0.84, 1.08)], ring(0.05, 16))
    for a in (0, 2.4, 3.9, np.pi):
        sweep("spoke", "black plastic", [(-0.39, 1.05, 1.20), np.array([-0.39, 1.05, 1.20]) + 0.18 * np.array([np.cos(a), np.sin(a) * np.sin(lean), np.sin(a) * np.cos(lean)])], ring(0.013, 8))
    box("mirror within", "black plastic", (-0.12, 1.12, 1.70), (0.12, 1.15, 1.77), 0.012)


def outside_parts():
    # Bumper: square, folded back at both ends.
    ahead = -0.905
    path = [(0.915, -0.44, 0), (0.915, -0.66, 0), (0.885, -0.735, 0), (0.80, -0.835, 0), (0.70, ahead, 0)]
    path = np.array([*path, *[(-x, y, z) for x, y, z in path[::-1]]]) + (0, 0, 0.635)
    path = np.concatenate([path[:5], np.linspace(path[4], path[5], 8)[1:-1], path[5:]])
    sweep("bumper", "black plastic", path, [(-0.002, -0.105), (0.012, -0.125), (0.10, -0.125), (0.10, 0.125), (0.018, 0.125), (0.0, 0.108), (-0.006, 0.03), (-0.006, -0.03)][::-1])
    box("bumper top", "black plastic", (-0.80, -0.86, 0.725), (0.80, -0.62, 0.757), 0.01)
    box("bumper middle", "black plastic", (-0.255, ahead - 0.035, 0.535), (0.255, ahead + 0.05, 0.742), 0.018)
    box("bumper grid", "dark", (-0.19, ahead - 0.038, 0.560), (0.19, ahead, 0.715), 0.006)
    for k in range(9):
        box("bumper bar", "black plastic", (-0.18 + 0.042 * k, ahead - 0.043, 0.565), (-0.158 + 0.042 * k, ahead - 0.02, 0.71), 0.004)
    box("fog lamp hollow", "dark", (0.52, ahead - 0.008, 0.595), (0.69, ahead + 0.03, 0.70), 0.008, True)
    turned("fog lamp", "chrome", (0.615, ahead - 0.004, 0.648), (0, -1, 0), [(-0.01, 0.036), (0.008, 0.036), (0.010, 0.031), (0.004, 0.026), (0.001, 0.0)], 32, True)
    turned("fog lamp cover", "clear", (0.615, ahead - 0.004, 0.648), (0, -1, 0), [(0.007, 0.032), (0.013, 0.020), (0.015, 0.0)], 32, True)
    box("number plate", "plate", (-0.186, ahead - 0.052, 0.575), (0.186, ahead - 0.044, 0.709), 0.003)
    # Flares over the front wheels, and the flaps behind them.
    arch = rounded([*ARCH, (-0.42, 0.40), (0.52, 0.40)], [0.03, 0.13, 0.13, 0.13, 0.10, 0.02, 0, 0], 0.02)
    arch = arch[arch[:, 1] > 0.485]
    arch = np.roll(arch, -int(np.argmax(np.linalg.norm(np.roll(arch, 1, 0) - arch, axis=1))), 0)
    middle = np.array([0.02, 0.45])
    out = arch - middle
    out /= np.linalg.norm(out, axis=1)[:, None]
    path = side(arch)
    sweep("flare", "black plastic", path, [(-0.012, -0.050), (0.055, -0.012), (0.066, 0.0), (0.066, 0.012), (0.050, 0.028), (-0.004, 0.082), (-0.012, 0.082)], np.stack([np.zeros(len(out)), out[:, 0], out[:, 1]], 1) * 1.0, mirror=True) if np.cross(np.gradient(path, axis=0)[5], (0, *out[5]))[0] > 0 else sweep("flare", "black plastic", path[::-1], [(-0.012, -0.050), (0.055, -0.012), (0.066, 0.0), (0.066, 0.012), (0.050, 0.028), (-0.004, 0.082), (-0.012, 0.082)], np.stack([np.zeros(len(out)), out[::-1, 0], out[::-1, 1]], 1), mirror=True)
    box("flap", "black rubber", (0.62, 0.505, 0.26), (0.885, 0.517, 0.60), 0.004, True)
    box("wheel house front", "dark", (0.40, -0.42, 0.88), (0.80, 0.50, 0.92), 0.01, True)
    box("wheel house within", "dark", (0.40, -0.60, 0.55), (0.45, 0.52, 1.10), 0.01, True)
    # Step below the doors.
    box("step", "black plastic", (0.70, 0.60, 0.415), (0.885, 2.42, 0.455), 0.012, True)
    for y in np.linspace(0.75, 2.27, 6):
        box("step grip", "black rubber", (0.76, y - 0.10, 0.450), (0.875, y + 0.10, 0.460), 0.004, True)
    # Mirrors on their arms.
    box("mirror", "black plastic", (0.905, 0.93, 1.285), (1.065, 1.035, 1.520), 0.030, True)
    box("mirror glass", "mirror", (0.920, 1.030, 1.302), (1.050, 1.0385, 1.505), 0.018, True)
    sweep("mirror arm", "black plastic", [(0.80, 0.955, 1.255), (0.865, 0.965, 1.268), (0.95, 0.985, 1.31)], ring(0.024, 14), (0, 1, 0), mirror=True)
    # The snorkel, up the right post.
    box("snorkel box", "black plastic", (-0.895, 0.16, 1.055), (-0.815, 0.74, 1.150), 0.020)
    low, high = np.array([-0.850, 0.70, 1.11]), np.array([-0.715, 1.175, 1.83])
    path = np.array([(-0.850, 0.60, 1.10), low, low + (0.004, 0.055, 0.075), low + (high - low) * 0.5 + (-0.008, -0.01, 0), high, high + (0, 0.02, 0.075)])
    t = np.linspace(0, 1, 30)
    path = np.stack([np.interp(t, np.linspace(0, 1, 6), path[:, k]) for k in range(3)], 1)
    for _ in range(3):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    sweep("snorkel", "black plastic", path, ring(0.038, 20, 0.92), (0, 1, 0))
    top = path[-1]
    turned("snorkel head", "black plastic", top - (0, 0, 0.012), (0, 0, 1), [(0, 0.045), (0.004, 0.074), (0.020, 0.077), (0.026, 0.062), (0.085, 0.052), (0.098, 0.044), (0.102, 0.0)], 40)
    # Antenna.
    sweep("antenna", "black plastic", [(0.775, 0.60, 1.25), (0.775, 0.66, 1.60), (0.775, 0.74, 1.98)], ring(0.0022, 6), (0, 1, 0))


def tray():
    """An alloy tray with sides that fold down, and the rack behind the cab."""
    front, back, wide, floor, high = 2.86, 4.72, 0.915, 0.955, 1.225
    box("tray floor", "alloy", (-wide + 0.01, front, floor - 0.045), (wide - 0.01, back, floor), 0.006)
    for y in np.linspace(front + 0.15, back - 0.12, 6):
        box("tray bearer", "alloy", (-0.86, y - 0.02, floor - 0.105), (0.86, y + 0.02, floor - 0.045), 0.004)

    def board(name, low, high_, along, mirror=False):  # one side: three pressed channels, a rail above and below
        steps = 3
        tall = (high_[2] - low[2]) / steps
        out = 0 if along == 1 else 1
        for k in range(steps):
            a, b = np.array(low, float), np.array(high_, float)
            a[2], b[2] = low[2] + k * tall + 0.0015, low[2] + (k + 1) * tall - 0.0015
            box(name, "alloy", a, b, 0.007, mirror)
            a[out], b[out] = high_[out] - 0.004, high_[out] + 0.006
            a[2], b[2] = a[2] + 0.018, a[2] + 0.030
            a[along] += 0.01
            b[along] -= 0.01
            box(name + " rib", "alloy", a, b, 0.003, mirror)

    board("side board", (wide - 0.028, front + 0.05, floor - 0.02), (wide, back - 0.035, high), 1, True)
    board("tail board", (-wide + 0.03, back - 0.028, floor - 0.02), (wide - 0.03, back, high), 0)
    for y in (front + 0.022, (front + back) / 2, back - 0.018):
        box("tray post", "alloy", (wide - 0.036, y - 0.022, floor - 0.05), (wide + 0.008, y + 0.022, high + 0.006), 0.005, True)
    for y in (front + 0.09, (front + back) / 2 + 0.07, back - 0.09):
        box("latch", "chrome", (wide + 0.002, y - 0.012, high - 0.085), (wide + 0.018, y + 0.012, high - 0.005), 0.004, True)
    for y in np.linspace(front + 0.3, back - 0.3, 3):
        box("hinge", "alloy", (wide - 0.01, y - 0.03, floor - 0.040), (wide + 0.012, y + 0.03, floor + 0.005), 0.005, True)
    # Rack: two uprights bent in at the top, a mesh for the window.
    lines = np.array([(0.80, front + 0.03, floor), (0.80, front + 0.03, 1.55), (0.755, front + 0.03, 1.90), (0.66, front + 0.03, 1.985), (0.0, front + 0.03, 1.985)])
    whole = rounded(np.concatenate([lines[:-1, ::2], lines[-2::-1, ::2] * (-1, 1)]), [0, 0.2, 0.09, 0.05, 0.05, 0.09, 0.2, 0], 0.03)
    cut = int(np.argmin(np.linalg.norm(whole - (0.80, floor), axis=1)))
    whole = np.roll(whole, -cut, 0)
    whole = np.array([p for p in whole if p[1] > floor + 1e-6])
    sweep("rack", "alloy", np.stack([whole[:, 0], np.full(len(whole), front + 0.03), whole[:, 1]], 1), [(-0.022, -0.020), (0.022, -0.020), (0.022, 0.020), (-0.022, 0.020)], (0, 1, 0))
    box("rack bar", "alloy", (-0.79, front + 0.012, 1.285), (0.79, front + 0.048, 1.325), 0.005)
    for x in (-0.52, -0.26, 0.0, 0.26, 0.52):
        box("rack rod", "alloy", (x - 0.010, front + 0.02, 1.32), (x + 0.010, front + 0.04, 1.97), 0.004)
    panel("head board", "alloy", lambda uv: np.stack([uv[:, 0], front + 0.036 + 0.004 * np.cos(uv[:, 1] * 2 * np.pi / 0.08), uv[:, 1]], 1), rounded([(-0.78, floor), (0.78, floor), (0.78, 1.29), (-0.78, 1.29)], 0.004), (0, 1, 0), cell=0.02)
    # Guards over the rear wheels, flaps, lamps and plate.
    t = np.radians(np.linspace(8, 172, 28))
    path = np.stack([np.full(28, REAR_TRACK / 2 + 0.01), AXLES + 0.455 * np.cos(t), TYRE + 0.42 * np.sin(t)], 1)
    sweep("rear guard", "black plastic", path, [(-0.16, -0.006), (0.16, -0.006), (0.16, -0.030), (0.166, -0.030), (0.166, 0.004), (-0.16, 0.004)], np.stack([np.zeros(28), np.cos(t), np.sin(t)], 1), mirror=True)
    box("rear flap", "black rubber", (0.60, AXLES + 0.47, 0.24), (0.875, AXLES + 0.482, 0.66), 0.004, True)
    box("lamp board", "black plastic", (-0.90, back - 0.075, floor - 0.165), (0.90, back - 0.035, floor - 0.048), 0.008)
    for a, b, stuff in ((0.60, 0.70, "white lamp"), (0.70, 0.79, "amber"), (0.79, 0.885, "red lamp")):
        box("rear lamp", stuff, (a + 0.001, back - 0.045, floor - 0.150), (b - 0.001, back - 0.018, floor - 0.065), 0.006, True)
    box("rear plate", "plate", (-0.186, back - 0.036, floor - 0.172), (0.186, back - 0.028, floor - 0.048), 0.003)
    sweep("tow bar", "black plastic", [(-0.55, back - 0.12, 0.60), (0.55, back - 0.12, 0.60)], [(-0.035, -0.035), (0.035, -0.035), (0.035, 0.035), (-0.035, 0.035)])
    box("tow tongue", "black plastic", (-0.035, back - 0.14, 0.555), (0.035, back + 0.07, 0.585), 0.004)
    turned("tow ball", "chrome", (0, back + 0.035, 0.585), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)


def below():
    """Frame, axles, springs: seen from the side and from afar only."""
    for x in (0.40,):
        box("frame", "dark metal", (x - 0.035, -0.80, 0.52), (x + 0.035, 4.62, 0.66), 0.008, True)
    for y in (-0.62, 0.55, 1.5, 2.45, 3.6, 4.5):
        sweep("cross piece", "dark metal", [(-0.40, y, 0.59), (0.40, y, 0.59)], ring(0.04, 12))
    for y, track, off in ((0.0, FRONT_TRACK, 0.18), (AXLES, REAR_TRACK, 0.0)):
        sweep("axle", "dark metal", [(-track / 2 + 0.05, y, TYRE), (track / 2 - 0.05, y, TYRE)], ring(0.045, 16))
        turned("differential", "dark metal", (off, y - 0.15, TYRE), (0, 1, 0), [(0, 0.0), (0.02, 0.09), (0.09, 0.145), (0.20, 0.145), (0.27, 0.09), (0.29, 0.0)], 28)
    sweep("prop shaft", "dark metal", [(0, 1.6, 0.55), (0, AXLES - 0.1, 0.41)], ring(0.036, 14), (0, 0, 1))
    sweep("track rod", "dark metal", [(-0.62, -0.17, 0.40), (0.62, -0.17, 0.40)], ring(0.016, 10))
    turned("coil", "dark metal", (0.50, 0.0, 0.42), (0, 0, 1), [(0.03 * k, 0.066 if k % 2 else 0.052) for k in range(13)], 24, True)
    for k in range(4):
        half = 0.62 - 0.12 * k
        ys = np.linspace(-half, half, 15)
        sweep("leaf spring", "dark metal", np.stack([np.full(15, 0.52), AXLES + ys, 0.475 - 0.010 * k + 0.24 * ys ** 2], 1), [(-0.033, -0.004), (0.033, -0.004), (0.033, 0.004), (-0.033, 0.004)], mirror=True)
    box("engine and gears", "dark", (-0.30, -0.45, 0.50), (0.30, 1.75, 0.72), 0.05)
    box("fuel tank", "dark", (-0.36, 3.45, 0.55), (0.36, 4.25, 0.80), 0.05)
    box("exhaust box", "dark metal", (-0.62, 1.95, 0.50), (-0.45, 2.55, 0.62), 0.05)
    sweep("exhaust", "dark metal", [(-0.53, 2.5, 0.56), (-0.53, 2.75, 0.62), (-0.55, 3.3, 0.86), (-0.60, 3.75, 0.70), (-0.80, 3.95, 0.60)], ring(0.027, 14))


def wheel(at, side_):
    """Tyre with tread, and a rim of six forked spokes."""
    out = np.array([side_, 0, 0])
    half = WIDE / 2
    grooves = (-0.052, 0.0, 0.052)

    def tread(t, along, radius):
        if radius < TYRE - 0.012:
            return np.full(len(t), radius)
        if any(abs(along - g) < 0.006 for g in grooves):
            return np.full(len(t), TYRE - 0.010)
        row = int(np.floor((along + half) / 0.052))
        phase = (t / (2 * np.pi) * 60 + 0.37 * row + along * 6) % 1
        return np.where(phase < 0.16, radius - 0.008, radius)

    across = [-0.112, -0.105, -0.085, -0.0601, -0.060, -0.0579, -0.057, -0.047, -0.0461, -0.040, -0.020, -0.0061, -0.005, 0.005, 0.0061, 0.020, 0.040, 0.0461, 0.047, 0.057, 0.0579, 0.060, 0.085, 0.105, 0.112]
    shoulder = lambda a: TYRE - 0.0045 * (abs(a) / half) ** 2 - 0.010 * max(0, (abs(a) - 0.098) / 0.016) ** 2  # noqa: E731
    wall = [(-half + 0.022, 0.206), (-half + 0.012, 0.222), (-half + 0.001, 0.262), (-half, 0.300), (-half + 0.004, 0.338), (-half + 0.013, 0.366)]
    outer = [(half - 0.013, 0.366), (half - 0.004, 0.338), (half - 0.003, 0.332), (half, 0.330), (half, 0.300), (half - 0.001, 0.270), (half - 0.004, 0.267), (half - 0.006, 0.240), (half - 0.012, 0.222), (half - 0.022, 0.206)]
    turned("tyre", "tyre rubber", at, out, [*wall, *[(a, shoulder(a)) for a in across], *outer], 480, wavy=tread)
    # The rim: its lip, the barrel within, and the black disc behind the spokes.
    turned("rim", "rim black", at, out, [(half - 0.030, 0.212), (half - 0.012, 0.2135), (half - 0.008, 0.210), (half - 0.010, 0.204), (half - 0.030, 0.199), (half - 0.060, 0.190), (-half + 0.05, 0.182), (-half + 0.03, 0.150)], 96)
    turned("rim lip", "rim silver", at, out, [(half - 0.0115, 0.2125), (half - 0.0072, 0.2105), (half - 0.0072, 0.2045), (half - 0.011, 0.203)], 96)
    turned("brake", "dark metal", at + out * (half - 0.13), out, [(0, 0.150), (0.024, 0.150), (0.024, 0.0)], 48)
    face_at = half - 0.026

    def disc(uv):  # the spokes lie on a shallow bowl
        r = np.linalg.norm(uv, axis=1)
        return np.asarray(at) + np.stack([side_ * (face_at - 0.022 * (1 - np.clip(r / 0.2, 0, 1)) ** 1.5 * 1.6), uv[:, 0], uv[:, 1]], 1)

    for k in range(6):
        a = k * np.pi / 3 + np.pi / 6
        turn = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
        fork = [(0.050, -0.026), (0.105, -0.030), (0.150, -0.066), (0.203, -0.074), (0.206, -0.036), (0.165, -0.032), (0.140, 0.0), (0.165, 0.032), (0.206, 0.036), (0.203, 0.074), (0.150, 0.066), (0.105, 0.030), (0.050, 0.026)]
        line = rounded(np.array(fork), [0.004, 0.02, 0.02, 0.004, 0.004, 0.012, 0.008, 0.012, 0.004, 0.004, 0.02, 0.02, 0.004], 0.02) @ turn
        panel("spoke", "rim silver", disc, line, out, roll=0.0035, deep=0.030, cell=0.03)
        panel("spoke below", "rim black", disc, grown(line, 0.005), out, roll=0.003, deep=0.030, sunk=0.006, cell=0.03)
        nut = np.asarray(at) + (side_ * (face_at - 0.030), 0.064 * np.cos(a + 0.52), 0.064 * np.sin(a + 0.52))
        turned("wheel nut", "chrome", nut, out, [(-0.01, 0.0105), (0.014, 0.0100), (0.020, 0.006), (0.020, 0.0)], 6)
    turned("hub", "rim black", at, out, [(face_at - 0.06, 0.088), (face_at - 0.034, 0.086), (face_at - 0.028, 0.080), (face_at - 0.026, 0.046), (face_at + 0.004, 0.043), (face_at + 0.010, 0.036), (face_at + 0.010, 0.0)], 48)


def materials():
    material("paint", COLOUR, 0, 0.35, coat=1)
    material("black plastic", (0.018, 0.018, 0.019), 0, 0.55)
    material("gloss black", (0.012, 0.012, 0.013), 0, 0.22)
    material("black rubber", (0.012, 0.012, 0.012), 0, 0.75)
    material("tyre rubber", (0.016, 0.016, 0.017), 0, 0.85)
    material("dark", (0.008, 0.008, 0.009), 0, 0.9)
    material("dark metal", (0.03, 0.03, 0.032), 0.4, 0.6)
    material("alloy", (0.62, 0.63, 0.65), 1, 0.42)
    material("rim silver", (0.72, 0.73, 0.75), 1, 0.28)
    material("rim black", (0.02, 0.02, 0.022), 0, 0.35)
    material("chrome", (0.80, 0.81, 0.83), 1, 0.10)
    material("mirror", (0.85, 0.87, 0.90), 1, 0.02)
    material("glass", (0.80, 0.86, 0.84), 0, 0.02, clear=0.95)
    material("dark glass", (0.30, 0.33, 0.33), 0, 0.02, clear=0.95)
    material("clear", (0.96, 0.97, 0.98), 0, 0.02, clear=1)
    material("trim", (0.035, 0.035, 0.037), 0, 0.7)
    material("trim light", (0.32, 0.31, 0.29), 0, 0.85)
    material("cloth", (0.055, 0.056, 0.060), 0, 0.9)
    material("amber", (0.85, 0.24, 0.01), 0, 0.12, coat=1)
    material("red lamp", (0.55, 0.008, 0.008), 0, 0.12, coat=1)
    material("white lamp", (0.75, 0.75, 0.75), 0, 0.12, coat=1)
    material("day light", (0.95, 0.97, 1.0), 0, 0.2, glow=0.6)
    material("lamp light", (0.9, 0.93, 1.0), 0, 0.1, glow=0.3)
    material("plate", (0.78, 0.78, 0.74), 0, 0.4)


def photograph():
    scene = bpy.context.scene
    world = bpy.data.worlds.new("sky")
    scene.world = world
    if not world.node_tree:
        world.use_nodes = True
    ground = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    ground.inputs["Color"].default_value, ground.inputs["Strength"].default_value = (0.62, 0.74, 0.92, 1), 0.9
    bpy.ops.mesh.primitive_plane_add(size=60)
    floor = bpy.data.materials.new("floor")
    floor.diffuse_color = (0.2, 0.2, 0.2, 1)
    bpy.context.object.data.materials.append(floor)
    bpy.ops.object.light_add(type="SUN", rotation=(np.radians(48), np.radians(12), np.radians(-35)))
    bpy.context.object.data.energy, bpy.context.object.data.angle = 3.2, 0.02
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 40, True
    scene.render.resolution_x, scene.render.resolution_y = 1500, 850
    from mathutils import Vector
    for name, eye, to, lens in (("front", (-4.6, -4.4, 1.75), (0, 1.15, 0.92), 45), ("side", (9.5, 1.85, 1.35), (0, 1.85, 0.95), 55), ("rear", (4.4, 8.2, 2.3), (0, 2.3, 0.9), 48), ("nose", (1.55, -2.7, 1.35), (0.15, -0.5, 0.92), 40)):
        bpy.ops.object.camera_add(location=eye)
        camera = bpy.context.object
        camera.rotation_euler = (Vector(to) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        camera.data.lens = lens
        scene.camera = camera
        scene.render.filepath = os.path.join(FOLDER, name + ".png")
        bpy.ops.render.render(write_still=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
materials()
for build in (doors, nose, cab, inside_cab, outside_parts, tray, below):
    build()
for y, track in ((0.0, FRONT_TRACK), (AXLES, REAR_TRACK)):
    for side_ in (1, -1):
        wheel(np.array([side_ * track / 2, y, TYRE]), side_)
os.makedirs(FOLDER, exist_ok=True)
print("triangles", sum(len(p.vertices) - 2 for o in bpy.context.scene.objects for p in o.data.polygons))
bpy.ops.export_scene.gltf(filepath=os.path.join(FOLDER, "ute_70.glb"), export_format="GLB")
if MORE.get("picture") == "1":
    photograph()
