"""The front that all cars of the 70 series share: wings, bonnet, face, lamps and bumper."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import MATERIALS, box, circle, grown, panel, ring, rounded, sweep, turned
from s70_skin import ARCH, CORNER, CREASES, GAP, LEFT, NOSE, NOSE_ROUND, NOSE_WIDE, TOP, WINGS, bonnet, bonnet_down_to, front, wing, wing_edge, wing_high

AHEAD = (0, -1, 0)
CHIN, FACE_LOW, FACE_HIGH, HUMP = 0.768, 0.852, 1.070, 1.104  # heights: of the lowest paint, and of the black face


def wings():
    end = WINGS + CORNER - CORNER * np.pi / 2 - 0.012
    top = lambda y: wing_high(y) - TOP + TOP * np.pi / 2 - 0.006  # noqa: E731
    upper = [(y, top(max(y, WINGS))) for y in np.linspace(0.70, end, 24)]
    line = rounded([(0.70, 0.475), *upper, (end, CHIN - 0.005), (-0.440, CHIN - 0.005), *ARCH[::-1][1:]], [0.03, 0.012, *[0.5] * 22, 0.012, 0.012, 0.02, *[0.09] * 4, 0.02])
    lamp = rounded([(end + 0.018, 0.905), (end + 0.155, 0.918), (end + 0.185, 1.062), (end + 0.018, 1.050)], 0.024)
    panel("wing", "paint", wing, grown(line, -GAP), LEFT, [lamp], deep=0.055, cell=0.016, creases=CREASES, mirror=True)  # folded in deep: beside the bonnet one sees it
    facing = (0.8, -0.6, 0)
    panel("indicator housing", "black plastic", wing, grown(lamp, 0.004), facing, [grown(lamp, -0.017)], roll=0.005, sunk=-0.018, deep=0.04, cell=0.015, mirror=True)
    panel("indicator", "amber", wing, grown(lamp, -0.015), facing, roll=0.006, sunk=-0.015, cell=0.015, mirror=True)
    panel("side lamp", "amber", wing, rounded([(0.545, 0.915), (0.625, 0.915), (0.625, 0.95), (0.545, 0.95)], 0.012), LEFT, roll=0.004, sunk=-0.010, mirror=True)


def hood():
    ys = np.linspace(0.605, NOSE + 0.20, 18)
    sides = [(wing_edge(y) - 0.002, y) for y in ys]
    xs = np.array([NOSE_WIDE - 0.001, 0.71, 0.69, 0.66, 0.60, 0.52, 0.465, 0.425, 0.30, 0.15, 0.0])
    low = [(x, bonnet_down_to(np.array([x]), HUMP + 0.006 if x < 0.44 else FACE_HIGH + 0.005)[0]) for x in xs]
    half = [*sides, *low]
    line = rounded([*half, *[(-x, y) for x, y in half[-2::-1]]], [0.02, *[0.4] * 17, 0.02, *[0.1] * 5, 0.02, 0.02, *[0.4] * 5, 0.02, 0.02, *[0.1] * 5, 0.02, *[0.4] * 17, 0.02], 0.02)
    panel("bonnet", "paint", bonnet, grown(line, -GAP), (0, -0.5, 1), deep=0.045, cell=0.018)


def face(name):
    black = rounded([(-0.640, FACE_LOW), (0.640, FACE_LOW), (0.700, 0.905), (0.700, FACE_HIGH), (0.465, FACE_HIGH), (0.425, HUMP), (-0.425, HUMP), (-0.465, FACE_HIGH), (-0.700, FACE_HIGH), (-0.700, 0.905)], [0.05, 0.05, 0.05, 0.02, 0.015, 0.015, 0.015, 0.015, 0.02, 0.05])
    # The paint round it: a narrow post at each side, and the chin with its slots.
    end = NOSE_WIDE - NOSE_ROUND + NOSE_ROUND * np.pi / 2 + 0.03
    under = [(x, z) for x, z in black[::-1] if z < FACE_HIGH - 0.02]
    under = sorted((p for p in under), key=lambda p: np.arctan2(p[0], 1.6 - p[1]))
    line = rounded([(-end, CHIN), (end, CHIN), (end, FACE_HIGH), (0.703, FACE_HIGH), *[(x, z) for x, z in under[::-1]], (-0.703, FACE_HIGH), (-end, FACE_HIGH)], [0.05, 0.05, 0.012, 0.012, *[0] * len(under), 0.012, 0.012], 0.02)
    slots = [rounded(p, 0.008) for p in ([(-0.40, 0.796), (-0.145, 0.796), (-0.145, 0.830), (-0.425, 0.830)], [(-0.125, 0.796), (0.125, 0.796), (0.125, 0.830), (-0.125, 0.830)], [(0.145, 0.796), (0.40, 0.796), (0.425, 0.830), (0.145, 0.830)])]
    panel("chin", "paint", front(), grown(line, -GAP), AHEAD, slots, cell=0.02)
    net = rounded([(-0.425, 0.880), (0.425, 0.880), (0.425, 1.050), (-0.425, 1.050)], 0.014)
    eyes = [circle((s * 0.566, 0.965), 0.091) for s in (1, -1)]
    panel("face", "black plastic", front(-0.004), grown(black, -0.001), AHEAD, [net, *eyes], roll=0.006, deep=0.05, cell=0.02)
    panel("strip in the hump", "gloss black", front(-0.006), rounded([(-0.40, 1.064), (0.40, 1.064), (0.385, 1.090), (-0.385, 1.090)], 0.008), AHEAD, roll=0.002)
    panel("behind the face", "dark", front(0.075), rounded([(-0.68, 0.77), (0.68, 0.77), (0.68, 1.07), (-0.68, 1.07)], 0.01), AHEAD)
    for k in range(5):
        box("radiator rib", "dark metal", (-0.40, NOSE + 0.058, 0.885 + 0.034 * k), (0.40, NOSE + 0.066, 0.893 + 0.034 * k), 0.002)
    for s in (1, -1):  # the net: flat diamonds
        for k in range(-7, 8):
            mid = k * 0.094
            t = np.linspace(-1, 1, 60)[:, None]
            line = np.array([mid, 0.965]) + t * (s * 0.165, 0.092)
            line = line[np.abs(line[:, 0]) < 0.430]
            if len(line) > 3:
                sweep("net", "gloss black", front(0.010)(line), [(-0.0042, -0.007), (0.0042, -0.007), (0.0030, 0.007), (-0.0030, 0.007)], AHEAD)
    box("camera", "black plastic", (-0.062, NOSE - 0.008, 0.880), (0.062, NOSE + 0.03, 0.925), 0.008)
    posts = rounded([(0.428, 0.868), (0.486, 0.868), (0.480, 1.062), (0.428, 1.062)], 0.008)
    panel("post by the net", "black plastic", front(-0.022), posts, AHEAD, roll=0.007, deep=0.03, mirror=True)
    if name:
        letters(name)
    for s in (1, -1):
        headlamp(s)


def letters(name):
    """A word on the net, in a plain broad type. None is in this repository: whoever owns such a car may write on their own what stands on it."""
    text = bpy.data.curves.new("letters", "FONT")
    text.body, text.align_x, text.align_y, text.size, text.extrude, text.bevel_depth = name, "CENTER", "CENTER", 0.075, 0.006, 0.0015
    text.space_character, text.offset = 1.25, 0.0022
    thing = bpy.data.objects.new("letters", text)
    thing.matrix_world = Matrix.Translation((0, NOSE - 0.006, 0.975)) @ Matrix.Rotation(np.pi / 2, 4, "X") @ Matrix.Diagonal((1.25, 1, 1, 1))
    bpy.context.scene.collection.objects.link(thing)
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.transform(thing.matrix_world)
    mesh.materials.clear()
    mesh.materials.append(MATERIALS["letters"])
    bpy.data.objects.remove(thing)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("letters", mesh))


def headlamp(s):
    at = front(0.004)(np.array([(s * 0.566, 0.965)]))[0]
    turned("lamp rim", "gloss black", at, AHEAD, [(-0.02, 0.0915), (0.012, 0.0915), (0.016, 0.0885), (0.010, 0.0855), (-0.004, 0.0845)], 72)

    def facets(t, along, radius):
        return radius * (1 + 0.018 * np.abs(np.sin(10 * t))) if -0.05 < along < -0.012 else np.full(len(t), radius)

    turned("lamp bowl", "lamp bowl", at, AHEAD, [(-0.004, 0.0845), (-0.012, 0.083), (-0.028, 0.072), (-0.040, 0.056), (-0.048, 0.034), (-0.050, 0.0)], 80, wavy=facets)
    for k in range(12):  # the lights of the day: a broken ring
        t = np.linspace(k * np.pi / 6 + 0.05, (k + 1) * np.pi / 6 - 0.05, 7)
        path = at + np.stack([0.077 * np.cos(t), np.full(7, -0.002), 0.077 * np.sin(t)], 1)
        sweep("day light", "day light", path, [(-0.005, -0.004), (0.005, -0.004), (0.005, 0.004), (-0.005, 0.004)], AHEAD)
    box("lamp shelf", "gloss black", at + (-0.064, 0.004, -0.004), at + (0.064, 0.045, 0.004), 0.002)
    turned("lamp eye", "chrome", at + (0, 0, 0.030), AHEAD, [(-0.045, 0.030), (-0.012, 0.028), (-0.010, 0.024), (-0.014, 0.023)], 40)
    turned("lamp lens", "lens", at + (0, 0, 0.030), AHEAD, [(-0.016, 0.0235), (-0.008, 0.019), (-0.003, 0.010), (-0.002, 0.0)], 32)
    turned("lamp cover", "clear", at, AHEAD, [(0.010, 0.0870), (0.016, 0.082), (0.023, 0.060), (0.027, 0.030), (0.028, 0.0)], 72)


def bumper():
    """Its middle stands out, its ends are folded back with the fog lamps in them; a ribbed step on top."""
    first, out = -0.945, 0.905
    half = np.array([(0.925, -0.395), (0.925, -0.60), (0.905, -0.665), (0.665, -0.885), (0.60, -0.925), (0.545, first), (0.30, first - 0.006), (0.0, first - 0.008)])
    line = np.concatenate([half, (half * (-1, 1))[-2::-1]])
    dense = np.concatenate([[p + (q - p) * k / 4 for k in range(4)] for p, q in zip(line, line[1:])] + [[line[-1]]])
    path = np.column_stack([dense, np.full(len(dense), 0.620)])
    sweep("bumper", "black plastic", path, [(0.030, -0.150), (0.12, -0.150), (0.12, 0.140), (0.012, 0.140), (0.003, 0.136), (0.0, 0.126), (0.0, -0.020), (0.022, -0.142)][::-1])
    deck = lambda uv: np.column_stack([uv, np.full(len(uv), 0.7605)])  # noqa: E731
    top = rounded([(0.905, -0.40), (0.905, -0.655), (0.655, -0.875), (0.545, first + 0.006), (-0.545, first + 0.006), (-0.655, -0.875), (-0.905, -0.655), (-0.905, -0.40), (-0.70, -0.40), (-0.70, -0.68), (0.70, -0.68), (0.70, -0.40)], 0.012)
    panel("bumper top", "black plastic", deck, top, (0, 0, 1), roll=0.004, deep=0.01, cell=0.06)
    for k in range(5):
        for x in (-0.44, -0.22, 0.0, 0.22, 0.44):
            box("step rib", "black rubber", (x - 0.102, -0.915 + 0.034 * k, 0.758), (x + 0.102, -0.898 + 0.034 * k, 0.7655), 0.003)
    box("bumper slot", "dark", (-0.50, first - 0.011, 0.692), (0.50, first + 0.05, 0.712), 0.004)
    for s in (1, -1):  # the line between the middle and the ends
        box("bumper joint", "dark", (s * 0.548 - 0.002, first - 0.001, 0.505), (s * 0.548 + 0.002, first + 0.03, 0.745), 0.0005)
    fold = np.array([0.665 - 0.905, -0.885 + 0.665])
    fold /= np.linalg.norm(fold)
    way = np.array([-fold[1], fold[0]])  # out of the folded end
    way *= -1 if way[1] > 0 else 1
    middle = np.array([0.785, -0.775])
    skin = lambda uv: np.column_stack([middle[0] - fold[0] * uv[:, 0], middle[1] - fold[1] * uv[:, 0], uv[:, 1]])  # noqa: E731
    facing = (way[0], way[1], 0)
    hollow = rounded([(-0.105, 0.590), (0.095, 0.605), (0.095, 0.705), (-0.105, 0.705)], 0.012)
    panel("fog lamp frame", "black plastic", skin, grown(hollow, 0.012), facing, [hollow], roll=0.004, sunk=-0.004, mirror=True)
    panel("fog lamp hollow", "dark", skin, hollow, facing, roll=0.002, sunk=-0.0012, mirror=True)
    for s in (1, -1):
        spot, look = np.array([s * (middle[0] - fold[0] * -0.03), middle[1] - fold[1] * -0.03, 0.652]), np.array([s * way[0], way[1], 0])
        turned("fog lamp", "chrome", spot, look, [(-0.01, 0.034), (0.007, 0.034), (0.009, 0.030), (0.003, 0.025), (0.0015, 0.0)], 40)
        turned("fog lamp cover", "clear", spot, look, [(0.006, 0.030), (0.011, 0.018), (0.013, 0.0)], 32)
    box("number plate", "plate", (-0.186, first - 0.022, 0.535), (0.186, first - 0.012, 0.669), 0.003)


def nose(name=""):
    for build in (wings, hood, lambda: face(name), bumper):
        build()
