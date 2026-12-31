"""The tail of the sedan: boot lid, lamps in two halves, bumper with its black foot, exhausts."""
import numpy as np

from panels import box, circle, grown, panel, rounded, sweep, turned
from sedan_8_body import ARCH, LEFT
from sedan_8_skin import BEHIND, GAP, LID_SIDE, RIDGE, lid, on_lid, skin, tail, up_to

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
    panel("boot lid", "paint", lid, line, (0, 0.7, 0.7), [lamp, lamp[::-1] * (-1, 1)], cell=0.018, deep=0.03, creases=(RIDGE - 0.006, RIDGE + 0.004))
    inner_lamp(lamp)
    # A bright bar from lamp to lamp; below it the plate, in shade.
    ends = float(on_lid([(4.205, 0.925)])[0, 0]) - 0.012
    level = float(on_lid([(4.30, 0.921)])[0, 1])
    x = np.linspace(-ends, ends, 40)
    sweep("boot bar", "chrome", lid(np.column_stack([x, np.full(40, level)])) + (0, 0.003, 0), [(-0.006, -0.0075), (0.004, -0.0085), (0.007, 0.0), (0.004, 0.0070), (-0.006, 0.0070)], (0, 0, 1))
    hollow = rounded([(-0.262, level + 0.013), (0.262, level + 0.013), (0.224, level + 0.158), (-0.224, level + 0.158)], 0.02)
    panel("plate hollow", "paint", lid, hollow, AFT, sunk=-0.0008, roll=0.006, deep=0.004, cell=0.02)
    y = float(lid(np.array([(0.0, level + 0.08)]))[0, 1])
    box("rear plate", "plate", (-0.186, y + 0.0065, 0.768), (0.186, y + 0.0115, 0.902), 0.003)
    box("rear plate holder", "black plastic", (-0.190, y - 0.02, 0.764), (0.190, y + 0.007, 0.906), 0.004)
    oval = circle((0, 0), 1, 64) * (0.050, 0.035) + (0, RIDGE + 0.066)
    panel("badge", "chrome", lid, oval, AFT, [grown(oval, -0.008)], roll=0.003, deep=0.012, sunk=-0.006, cell=0.01)
    box("rear eye", "black plastic", (-0.022, y + 0.002, 0.912), (0.022, y + 0.020, 0.930), 0.004)


def lamp_layers(name, surface, line, facing, upper, bright, lower, dark=()):
    """A lamp behind clear plastic: a red bar along its top, white glass in the middle, red below."""
    panel(name + " edge", "gloss black", surface, grown(line, -0.001), facing, [grown(line, -0.0056)], roll=0.002, deep=0.05, sunk=0.0, cell=0.02, mirror=True)
    panel(name + " ground", "gloss black", surface, grown(line, -0.003), facing, sunk=0.040, deep=0.042, cell=0.02, mirror=True)
    panel(name + " cover", "clear", surface, grown(line, -0.0045), facing, roll=0.001, deep=0.002, sunk=0.001, cell=0.016, mirror=True)
    for part, stuff, outline, sunk in ((" red", "red lamp", upper, 0.006), (" white", "lamp bowl", bright, 0.016), (" stop light", "red lamp", lower, 0.008), (" dark", "lens", dark, 0.012)):
        if len(outline):
            panel(name + part, stuff, surface, outline, facing, roll=0.0025, deep=0.03, sunk=sunk, cell=0.014, mirror=True)


def outer_lamp():
    line = rounded([*LAMP_TOP[:-1], (3.860, 0.946), *[(u - 0.006, v) for u, v in SPLIT[1:]], (3.860, 0.8105), (3.699, 0.800), *LAMP_LOW[::-1]], [0.012, 0.02, *[0.3] * 5, 0.004, *[0.1] * 3, 0.004, 0.3, 0.3, 0.012, 0.3, 0.3, 0.3], 0.012)
    red = rounded([(3.300, 0.905), (3.345, 0.939), (3.440, 0.943), (3.565, 0.944), (3.771, 0.942), (3.858, 0.9405), (3.874, 0.918), (3.700, 0.919), (3.560, 0.915), (3.420, 0.913)], [0.004, 0.02, 0.3, 0.3, 0.3, 0.003, 0.003, 0.3, 0.3, 0.3], 0.012)
    white = rounded([(3.640, 0.804), (3.622, 0.830), (3.660, 0.895), (3.690, 0.912), (3.866, 0.911), (3.878, 0.892), (3.791, 0.876), (3.734, 0.860), (3.690, 0.815), (3.675, 0.806)], [0.004, 0.02, 0.03, 0.02, 0.004, 0.006, 0.05, 0.03, 0.03, 0.01], 0.012)
    stop = rounded([(3.700, 0.807), (3.745, 0.852), (3.795, 0.868), (3.890, 0.882), (3.912, 0.848), (3.934, 0.818), (3.860, 0.8155)], [0.006, 0.03, 0.05, 0.004, 0.05, 0.004, 0.3], 0.012)
    dark = rounded([(3.330, 0.893), (3.440, 0.905), (3.560, 0.908), (3.646, 0.905), (3.606, 0.828), (3.560, 0.826), (3.456, 0.855)], [0.004, 0.2, 0.2, 0.01, 0.01, 0.03, 0.2], 0.012)
    lamp_layers("tail lamp", skin, line, (0.8, 0.6, 0), red, white, stop, dark)
    for k in range(3):
        a = np.array([(3.365 + 0.045 * k, 0.8935 - 0.012 * k), (3.500, 0.8955 - 0.013 * k), (3.628 - 0.012 * k, 0.8935 - 0.014 * k)])
        sweep("lamp line", "chrome", skin(a) - (0.009, 0, 0), [(-0.0012, -0.004), (0.0012, -0.004), (0.0012, 0.003), (-0.0012, 0.003)], LEFT, mirror=True)


def inner_lamp(line):
    of = lambda points, radii: rounded(on_lid(points), radii, 0.012)  # noqa: E731
    red = of([(3.886, 0.940), (3.966, 0.942), (4.068, 0.939), (4.187, 0.926), (4.240, 0.897), (4.205, 0.873), (4.140, 0.831), (4.056, 0.8255), (3.976, 0.8205), (3.958, 0.846), (3.946, 0.866), (4.120, 0.878), (4.162, 0.899), (4.140, 0.913), (3.905, 0.916)],
             [0.003, 0.2, 0.2, 0.01, 0.01, 0.01, 0.01, 0.2, 0.003, 0.1, 0.004, 0.02, 0.01, 0.02, 0.004])
    white = of([(3.913, 0.909), (4.130, 0.907), (4.150, 0.898), (4.118, 0.885), (3.941, 0.874)], [0.004, 0.02, 0.006, 0.02, 0.004])
    lamp_layers("lid lamp", lid, line, AFT, red, white, ())


def behind(points):
    return [(BEHIND - u, v) for u, v in points]


def whole(half):
    half = behind(half)
    return [(0.0, half[0][1]), *half[1:-1], (0.0, half[-1][1]), *[(-a, v) for a, v in half[-2:0:-1]]]


FOOT = [(3.4655, 0.2600), (3.573, 0.3240), (3.700, 0.3905), (3.800, 0.4170), (3.925, 0.4370), (3.965, 0.4380), (3.952, 0.4210), (4.045, 0.4090), (4.245, 0.4130), (BEHIND, 0.4110)]  # the edge between paint and black


def bumper():
    lid_low = [(BEHIND, 0.6600), (4.462, 0.6600), (4.269, 0.6622), (4.126, 0.6642), (4.083, 0.6675), (4.051, 0.6800), (4.017, 0.7080), (3.987, 0.7560), (3.960, 0.8090)]
    arch = [(u, v) for u, v in ARCH if u > 3.120]
    line = rounded(whole([*lid_low, (3.860, 0.8085), (3.699, 0.7985), (3.645, 0.7905), *SEAM[-2::-1], *arch, (3.350, 0.2460), *FOOT]), 0.004, 0.02)
    panel("rear bumper", "paint", tail(), grown(line, -GAP), AFT, cell=0.016, deep=0.045)
    low = [(BEHIND, 0.268), (4.300, 0.262), (4.050, 0.250), (3.800, 0.238), (3.564, 0.231), (3.4655, 0.2585)]
    glow = rounded(behind([(3.746, 0.3720), (3.782, 0.3960), (3.860, 0.4110), (3.918, 0.4185), (3.896, 0.4030), (3.860, 0.3840)]), [0.004, 0.02, 0.2, 0.003, 0.01, 0.2], 0.012)
    foot = [(BEHIND, 0.4080), *FOOT[-2::-1]]
    panel("rear foot", "black plastic", tail(), rounded(whole([*[(u, v - 0.002) for u, v in foot[:-1]], *low[::-1]]), 0.004, 0.02), AFT, [glow, glow[::-1] * (-1, 1)], sunk=0.003, deep=0.05, cell=0.02)
    panel("rear reflector", "red lamp", tail(), grown(glow, -0.001), AFT, sunk=0.008, roll=0.002, deep=0.02, cell=0.012, mirror=True)
    for s in (1, -1):
        at = np.array([s * 0.585, 3.590, 0.262])
        turned("exhaust", "chrome", at, (0, 1, -0.10), [(-0.10, 0.034), (0.085, 0.040), (0.090, 0.0385), (0.085, 0.036), (-0.02, 0.034), (-0.02, 0.0)], 40)
    box("under the tail", "dark", (-0.62, 3.20, 0.235), (0.62, 3.66, 0.40), 0.03)


def rear():
    for build in (boot, outer_lamp, bumper):
        build()
