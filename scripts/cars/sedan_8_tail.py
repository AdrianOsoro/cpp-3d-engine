"""The tail of the sedan: boot lid, lamps in two halves, bumper with its black foot, exhausts."""
import numpy as np

from bumpers import parking_eye
from panels import box, circle, grown, inside, loft, panel, rounded, smooth, sweep, turned
from pressing import Pressed
from sedan_8_body import ARCH, LEFT
from sedan_8_skin import BEHIND, GAP, RIDGE, lid, on_lid, skin, tail

AFT = (0, 1, 0)
SEAM = [(3.118, 0.584), (3.211, 0.597), (3.352, 0.605), (3.470, 0.614), (3.522, 0.634), (3.577, 0.706), (3.643, 0.791)]  # between side and bumper, from the arch
LAMP_TOP = [(3.276, 0.912), (3.284, 0.931), (3.338, 0.946), (3.433, 0.949), (3.565, 0.950), (3.671, 0.949), (3.771, 0.948), (3.864, 0.946)]  # the outer half's upper edge
LAMP_LOW = [(3.302, 0.891), (3.456, 0.848), (3.557, 0.819), (3.632, 0.794)]
SPLIT = [(3.864, 0.946), (3.888, 0.913), (3.915, 0.871), (3.940, 0.838), (3.957, 0.813)]  # between its halves
LID_SEAM = [(3.440, 1.186), (3.484, 1.138), (3.526, 1.093), (3.582, 1.060), (3.640, 1.041), (3.722, 1.015), (3.805, 0.986), (3.846, 0.965)]
INNER = [(3.876, 0.9445), (3.966, 0.947), (4.068, 0.944), (4.190, 0.931), (4.250, 0.898), (4.208, 0.869), (4.147, 0.826), (4.056, 0.820), (3.968, 0.815), (3.951, 0.838), (3.927, 0.871), (3.900, 0.913)]


def boot():
    ways = np.linspace(0.006, lid.long - 0.004, 60)
    wide = lid.wide(ways) - GAP - 0.001
    line = rounded([*zip(wide, ways), *zip(-wide[::-1], ways[::-1])], 0.02, 0.02)
    lamp = rounded(on_lid(INNER), [0.004, *[0.2] * 2, 0.012, 0.012, 0.01, 0.01, 0.2, 0.004, 0.1, 0.1, 0.1], 0.012)
    metal = pressed_lid()
    panel("boot lid", "paint", metal, line, (0, 0.7, 0.7), [lamp, lamp[::-1] * (-1, 1)], cell=0.018, deep=0.03, creases=(RIDGE - 0.006, RIDGE + 0.004), folds=metal.folds())
    inner_lamp(lamp)
    # A painted bar from lamp to lamp; below it the plate, in shade.
    x = np.linspace(-0.352, 0.352, 60)
    level = way_at(0.941)
    sweep("boot bar", "paint", lid(np.column_stack([x, np.full(60, level)])), [(-0.004, -0.0150), (0.011, -0.0155), (0.0130, -0.0140), (0.0045, 0.0145), (0.0030, 0.0155), (-0.004, 0.0155)], (0, 0, 1))
    y = float(lid(np.array([(0.0, way_at(0.81))]))[0, 1])
    box("rear plate", "plate", (-0.186, y + 0.0065, 0.745), (0.186, y + 0.0115, 0.879), 0.003)
    box("rear plate holder", "black plastic", (-0.190, y - 0.02, 0.741), (0.190, y + 0.007, 0.883), 0.004)
    oval = circle((0, 0), 1, 64) * (0.058, 0.038) + (0, way_at(1.010))
    panel("badge", "chrome", lid, oval, AFT, [grown(oval, -0.008)], roll=0.003, deep=0.012, sunk=-0.006, cell=0.01)
    box("rear eye", "black plastic", (-0.022, y + 0.002, 0.908), (0.022, y + 0.016, 0.924), 0.004)
    spoiler()


def way_at(z):
    """How far down the lid's middle a height is."""
    ways = np.linspace(RIDGE + 0.01, lid.long, 200)
    return float(np.interp(-z, -lid(np.column_stack([0 * ways, ways]))[:, 2], ways))


def pressed_lid():
    """The lid with the wide hollow in which the plate stands."""
    top, low = way_at(0.922), way_at(0.700)
    return Pressed(lid, rounded([(-0.375, top), (0.375, top), (0.365, top + 0.035), (0.262, low - 0.018), (0.232, low), (-0.232, low), (-0.262, low - 0.018), (-0.365, top + 0.035)], [0.004, 0.004, 0.02, 0.03, 0.04, 0.04, 0.03, 0.02], 0.02), 0.016, 0.045, (0, -1, 0.1))


def spoiler():
    """A lip along the lid's edge; towards its ends it grows thin and runs forward."""
    x = np.linspace(-0.600, 0.600, 90)
    part = np.abs(x) / 0.600
    thick = np.clip((1 - part) / 0.10, 0.12, 1) ** 0.6
    path = lid(np.column_stack([x, RIDGE - 0.012 - 0.085 * np.clip((part - 0.86) / 0.14, 0, 1) ** 1.6]))
    profile = np.array([(-0.085, 0.000), (-0.040, 0.0085), (0.006, 0.0190), (0.0125, 0.0195), (0.0135, 0.0165), (0.004, -0.006), (-0.030, -0.006)])
    rows = [path + np.outer(a * thick, (0, 1, 0)) + np.outer(b * thick, (0, 0, 1)) for a, b in profile]
    for one, other in zip(rows, [*rows[1:], rows[0]]):
        loft("spoiler", "paint", one, other, 0, (0, 0.3, 1), mirror=False, across=3)


def layer(name, stuff, surface, line, facing, sunk, roll=0.002, deep=0.03):
    panel(name, stuff, surface, line, facing, roll=roll, deep=deep, sunk=sunk, cell=0.014, mirror=True)


def shell(name, surface, line, facing):
    """What every half has: a black edge, a dark ground, and clear plastic over all."""
    panel(name + " edge", "gloss black", surface, grown(line, -0.001), facing, [grown(line, -0.0048)], roll=0.0014, deep=0.05, sunk=0.0, cell=0.02, mirror=True)
    panel(name + " ground", "gloss black", surface, grown(line, -0.003), facing, sunk=0.040, deep=0.042, cell=0.02, mirror=True)
    panel(name + " cover", "clear", surface, grown(line, -0.0036), facing, roll=0.001, deep=0.002, sunk=0.001, cell=0.016, mirror=True)


def prisms(name, place, outline, wide, high, inward):
    """Bright upright steps side by side in two rows or more, wherever `outline` leaves room."""
    low, top = np.min(outline, 0), np.max(outline, 0)
    for v in np.arange(low[1], top[1] - high / 2, high):
        for u in np.arange(low[0], top[0] - wide / 2, wide):
            way = np.linspace((u + wide / 2, v + 0.06 * high), (u + wide / 2, v + 0.94 * high), 12)
            ends = way[inside(way, np.asarray(outline))][[0, -1]] if inside(way, np.asarray(outline)).sum() > 3 else ()
            if len(ends):
                sweep(name, "chrome", place(np.linspace(*ends, 3)) + inward, [(-0.46 * wide, -0.004), (0.46 * wide, -0.004), (0.10 * wide, 0.004), (-0.10 * wide, 0.004)], -np.asarray(inward), mirror=True)


def outer_lamp():
    out, inward = (0.8, 0.6, 0), np.array([-0.8, -0.6, 0])
    line = rounded([*LAMP_TOP[:-1], (3.860, 0.946), *[(u - 0.006, v) for u, v in SPLIT[1:]], (3.860, 0.8105), (3.699, 0.800), *LAMP_LOW[::-1]], [0.012, 0.02, *[0.3] * 5, 0.004, *[0.1] * 3, 0.004, 0.3, 0.3, 0.012, 0.3, 0.3, 0.3], 0.012)
    shell("tail lamp", skin, line, out)
    red = rounded([(3.300, 0.905), (3.345, 0.939), (3.440, 0.943), (3.565, 0.944), (3.771, 0.942), (3.858, 0.9405), (3.874, 0.918), (3.700, 0.919), (3.560, 0.915), (3.420, 0.913)], [0.004, 0.02, 0.3, 0.3, 0.3, 0.003, 0.003, 0.3, 0.3, 0.3], 0.012)
    layer("tail lamp red", "reflector red", skin, red, out, 0.006)
    clear = rounded([(3.640, 0.804), (3.622, 0.830), (3.660, 0.895), (3.690, 0.912), (3.866, 0.911), (3.878, 0.892), (3.791, 0.876), (3.734, 0.860), (3.690, 0.815), (3.675, 0.806)], [0.004, 0.02, 0.03, 0.02, 0.004, 0.006, 0.05, 0.03, 0.03, 0.01], 0.012)
    layer("tail lamp clear", "lamp bowl", skin, clear, out, 0.024)
    prisms("lamp prism", skin, clear, 0.0115, 0.0172, inward * 0.018)
    stop = rounded([(3.700, 0.807), (3.745, 0.852), (3.795, 0.868), (3.890, 0.882), (3.912, 0.848), (3.934, 0.818), (3.860, 0.8155)], [0.006, 0.03, 0.05, 0.004, 0.05, 0.004, 0.3], 0.012)
    layer("tail lamp stop light", "reflector red", skin, stop, out, 0.008)
    dark = rounded([(3.330, 0.893), (3.440, 0.905), (3.560, 0.908), (3.646, 0.905), (3.606, 0.828), (3.560, 0.826), (3.456, 0.855)], [0.004, 0.2, 0.2, 0.01, 0.01, 0.03, 0.2], 0.012)
    layer("tail lamp dark", "smoky", skin, dark, out, 0.020)
    for k in range(5):
        a = np.array([(3.375 + 0.035 * k, 0.8935 - 0.0100 * k), (3.500, 0.8975 - 0.0110 * k), (3.628 - 0.008 * k, 0.8960 - 0.0115 * k)])
        sweep("lamp line", "satin black", skin(a) + inward * 0.014, [(-0.0012, -0.004), (0.0012, -0.004), (0.0012, 0.003), (-0.0012, 0.003)], LEFT, mirror=True)
    glow = [([(3.330, 0.922), (3.420, 0.931), (3.560, 0.9325), (3.770, 0.9325), (3.861, 0.9310)], 0.0030), ([(3.755, 0.838), (3.830, 0.8475), (3.905, 0.8500)], 0.0022)]
    for path, half in glow:
        sweep("tail light line", "tail light", skin(smooth(np.array(path), 2)) + inward * 0.003, [(-half, -0.002), (half, -0.002), (half * 0.8, 0.0025), (-half * 0.8, 0.0025)], LEFT, mirror=True)


def inner_lamp(line):
    of = lambda points, radii: rounded(on_lid(points), radii, 0.012)  # noqa: E731
    shell("lid lamp", lid, line, AFT)
    red = of([(3.886, 0.940), (3.966, 0.942), (4.068, 0.939), (4.187, 0.926), (4.240, 0.897), (4.205, 0.873), (4.140, 0.831), (4.056, 0.8255), (3.976, 0.8205), (3.958, 0.846), (3.946, 0.866), (4.120, 0.878), (4.162, 0.899), (4.140, 0.913), (3.905, 0.916)],
             [0.003, 0.2, 0.2, 0.01, 0.01, 0.01, 0.01, 0.2, 0.003, 0.1, 0.004, 0.02, 0.01, 0.02, 0.004])
    layer("lid lamp red", "red lamp", lid, red, AFT, 0.010)
    clear = of([(3.913, 0.909), (4.130, 0.907), (4.150, 0.898), (4.118, 0.885), (3.941, 0.874)], [0.004, 0.02, 0.006, 0.02, 0.004])
    layer("lid lamp clear", "lamp bowl", lid, clear, AFT, 0.022)
    prisms("lamp prism", lid, clear, 0.0115, 0.0155, np.array([0, -0.017, 0]))
    # Two lines of light, one within the other, run round the point.
    for path, half in (([(3.899, 0.9305), (4.068, 0.9300), (4.178, 0.9180), (4.224, 0.8970), (4.196, 0.8790), (4.134, 0.8395), (4.056, 0.8345), (3.976, 0.8300)], 0.0030),
                       ([(4.150, 0.9070), (4.176, 0.8980), (4.128, 0.8690), (4.050, 0.8600), (3.962, 0.8560)], 0.0018)):
        way = smooth(np.array(on_lid(path)), 1)
        sweep("lid light line", "tail light", lid(way) + (0, -0.006, 0), [(-half, -0.002), (half, -0.002), (half * 0.8, 0.0025), (-half * 0.8, 0.0025)], AFT, mirror=True)


def behind(points):
    return [(BEHIND - u, v) for u, v in points]


def whole(half):
    half = behind(half)
    return [(0.0, half[0][1]), *half[1:-1], (0.0, half[-1][1]), *[(-a, v) for a, v in half[-2:0:-1]]]


FOOT = [(3.4655, 0.2350), (3.564, 0.2820), (3.660, 0.3420), (3.707, 0.3620), (3.760, 0.3780), (3.983, 0.3880), (4.088, 0.3920), (4.120, 0.4180), (4.156, 0.4270), (4.342, 0.4310), (BEHIND, 0.4290)]  # the paint's lower edge
FRAME = [(4.016, 0.2920), (4.049, 0.2920), (4.104, 0.3710), (4.137, 0.4080), (4.173, 0.4170), (4.342, 0.4205), (BEHIND, 0.4190)]  # the inner edge of the painted hoop
REFLECTOR = [(3.725, 0.3960), (3.745, 0.4170), (3.777, 0.4290), (3.924, 0.4350), (3.888, 0.4040), (3.800, 0.3990)]
VENT = [(3.655, 0.7780), (3.706, 0.7800), (3.668, 0.7050), (3.634, 0.6300), (3.622, 0.5980), (3.592, 0.6050), (3.606, 0.6600), (3.628, 0.7200)]


def slots():
    """An upright vent behind each rear wheel, with short fins across it. No air goes through."""
    line = rounded(behind(VENT), [0.003, 0.004, 0.2, 0.1, 0.008, 0.008, 0.1, 0.2], 0.012)
    panel("rear vent", "satin black", tail(), grown(line, -0.0008), AFT, [grown(line, -0.0060)], roll=0.002, deep=0.03, sunk=0.001, cell=0.012, mirror=True)
    panel("rear vent's floor", "dark", tail(), grown(line, -0.003), AFT, sunk=0.022, deep=0.004, cell=0.02, mirror=True)
    for v in (0.632, 0.662, 0.692, 0.722, 0.752):
        a = np.interp(v, *np.array([VENT[k] for k in (5, 6, 7, 0)]).T[::-1]), np.interp(v, *np.array([VENT[k] for k in (4, 3, 2, 1)]).T[::-1])
        path = tail(-0.014)(np.array(behind([(u, v) for u in np.linspace(*a, 4)])))
        sweep("rear vent fin", "satin black", path, [(-0.010, -0.0015), (0.010, -0.0015), (0.010, 0.0015), (-0.010, 0.0015)], (0, 0, 1), mirror=True)
    return line


def bumper():
    lid_low = [(BEHIND, 0.6600), (4.462, 0.6600), (4.269, 0.6622), (4.126, 0.6642), (4.083, 0.6675), (4.051, 0.6800), (4.017, 0.7080), (3.987, 0.7560), (3.960, 0.8090)]
    arch = [(u, v) for u, v in ARCH if u > 3.120]
    line = rounded(whole([*lid_low, (3.860, 0.8085), (3.699, 0.7985), (3.645, 0.7905), *SEAM[-2::-1], *arch, (3.350, 0.2300), *FOOT]), 0.004, 0.02)
    glow, vent = rounded(behind(REFLECTOR), [0.004, 0.01, 0.02, 0.003, 0.03, 0.05], 0.012), slots()
    panel("rear bumper", "paint", tail(), grown(line, -GAP), AFT, [glow, glow[::-1] * (-1, 1), vent, vent[::-1] * (-1, 1)], roll=0.003, cell=0.016, deep=0.045)
    panel("rear reflector", "red lamp", tail(), grown(glow, -0.001), AFT, sunk=0.004, roll=0.002, deep=0.02, cell=0.012, mirror=True)
    for s in (1, -1):  # the eyes that watch the distance
        parking_eye(tail(), (s * (BEHIND - 3.835), 0.628), AFT)


def under():
    """Below the paint: a painted hoop, in it a shining black field with a keel, and on both sides dark hollows; from the left one look the two exhausts."""
    hoop = [*FOOT[-1:5:-1], *FRAME]
    panel("rear hoop", "paint", tail(0.006), rounded(whole([(u, v - 0.001) for u, v in hoop]), 0.003, 0.02), AFT, roll=0.004, deep=0.05, cell=0.012)
    field = [(BEHIND, 0.424), (4.170, 0.421), (4.130, 0.412), (4.095, 0.372), (4.060, 0.300), (BEHIND, 0.294)]
    panel("rear field", "gloss black", tail(-0.022), rounded(whole(field), 0.004, 0.02), AFT, deep=0.04, cell=0.02)
    foot = [(BEHIND, 0.322), (4.075, 0.322), (4.055, 0.292), (BEHIND, 0.286)]
    panel("rear foot", "satin black", tail(-0.004), rounded(whole(foot), 0.003, 0.02), AFT, roll=0.004, deep=0.05, cell=0.02)
    ways = np.linspace(0.421, 0.290, 6)
    ridge = tail(0.004)(np.column_stack([0 * ways, ways]))
    for s in (1, -1):
        side = tail(-0.024)(np.column_stack([s * np.linspace(0.024, 0.050, 6), ways]))
        loft("rear keel", "satin black", ridge, side, 0, (s, 1, 0), mirror=False, across=4)
    hollow = [(4.095, 0.394), (3.983, 0.394), (3.760, 0.384), (3.700, 0.366), (3.560, 0.288), (3.500, 0.250), (4.030, 0.250)]
    panel("rear hollow", "dark", tail(-0.150), rounded(behind(hollow), 0.004, 0.02), AFT, deep=0.02, cell=0.03, mirror=True)
    for x in (0.700, 0.612):
        end = float(tail()(np.array([(x + 0.02, 0.300)]))[0, 1]) - 0.004
        turned("exhaust", "chrome", (x, end - 0.10, 0.297), (0, 1, -0.05), [(-0.16, 0.034), (0.092, 0.0360), (0.098, 0.0352), (0.096, 0.0335), (0.070, 0.0325)], 48)
        turned("exhaust's inside", "dark", (x, end - 0.10, 0.297), (0, 1, -0.05), [(0.072, 0.0327), (-0.060, 0.0310), (-0.060, 0.0)], 32)
    box("under the tail", "dark", (-0.62, 3.20, 0.245), (0.62, 3.56, 0.40), 0.03)


def rear():
    for build in (boot, outer_lamp, bumper, under):
        build()
