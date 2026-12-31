"""The tail lamps of the 70 series' wagon. Each is one piece of plastic that runs round the car's corner in a soft bend, let into black rubber, and narrower
towards its top and foot. From above: smooth red, red over ribs with a bulb behind them, red with a reflector, and at the foot clear with prisms. The
indicators are in the bumper. Traced in photographs from behind, from the side and from between."""
import numpy as np

from panels import grown, panel, rounded, turned
from pictures import field, lay, pictured, sheet, step
from s70_skin import table

FORE, AFT, BEND = 3.654, 3.729, 0.024  # y of its ends, and how round its corner is
RUBBER = 0.017  # how far the rubber shows ahead of it
LOW, HIGH = 0.664, 1.017
INNER = 0.7325  # x of its edge beside the door
ALONG = AFT - BEND - FORE  # of its side
AROUND = ALONG + BEND * np.pi / 2
HINDWARDS, OUTWARDS = (0, 1, 0), (0.7, 0.7, 0)
WIDE = table([(LOW - 0.02, 0.800), (0.738, 0.8375), (0.967, 0.8375), (HIGH + 0.02, 0.809)], 0.007)  # x of its side at each height
SPLITS = (0.7395, 0.8110, 0.9245)  # heights of the lines between its parts


def lens(uv):  # u: from its fore edge back along the side, round the corner and in along the back
    u, z = uv[:, 0], uv[:, 1]
    turn = np.clip((u - ALONG) / BEND, 0, np.pi / 2)
    beyond = np.maximum(u - AROUND, 0)
    return np.column_stack([WIDE(z) - BEND * (1 - np.cos(turn)) - beyond, np.where(turn > 0, FORE + ALONG + BEND * np.sin(turn), FORE + u), z])


def inner(z):  # u of its edge beside the door
    return AROUND + WIDE(np.asarray(z, float)) - BEND - INNER


def outline(more=0.0):
    zs = np.linspace(LOW, HIGH, 15)
    line = [(0, LOW), *[(float(inner(z)), z) for z in zs], (0, HIGH)]
    return grown(rounded(line, [0.022, 0.008, *[0.0] * 13, 0.006, 0.010], 0.02), more)


def picture():
    size = (float(inner(0.85)), HIGH - LOW)
    colours, u, z = sheet(size, 3000)
    z = z + LOW
    ribs = 0.5 + 0.5 * np.cos(u * 2 * np.pi / 0.0046)
    lay(colours, step(z, SPLITS[0], 0.0008), (0.50, 0.0010, 0.005))
    lay(colours, step(z, 0.967, 0.0012), (0.42, 0.022, 0.036))
    lay(colours, field(u, z, (0.004, SPLITS[2]), (0.030, 0.966), 0.006), (0.80, 0.001, 0.003))
    lay(colours, 0.35 * field(u, z, (0.075, SPLITS[2]), (0.095, 0.966), 0.014), (0.20, 0.001, 0.004))
    # Ribs, dark above and at the side, and the bulb shines through.
    part = field(u, z, (-1, SPLITS[1]), (1, SPLITS[2]), 0.0008)
    lay(colours, part, (0.33, 0.0006, 0.0025))
    glow = np.exp(-((u - 0.112) / 0.040) ** 2 - ((z - 0.850) / 0.034) ** 2)
    lay(colours, part * np.clip(1.05 * glow, 0, 1), (0.88, 0.001, 0.006))
    lay(colours, part * 0.20 * ribs, (0.06, 0.0, 0.001))
    lay(colours, part * 0.85 * np.exp(-(((u - 0.036) / 0.017) ** 4) - ((z - 0.842) / 0.010) ** 4), (0.045, 0.0, 0.001))
    dots = (np.abs((u / 0.0055) % 1 - 0.5) < 0.17) & (np.abs((z / 0.0052) % 1 - 0.5) < 0.17)
    lay(colours, 0.7 * dots * field(u, z, (0.098, 0.861), (0.126, 0.880), 0.002), (0.80, 0.02, 0.10))
    # The reflector.
    part = field(u, z, (-1, SPLITS[0]), (1, SPLITS[1]), 0.0008)
    lay(colours, part, (0.31, 0.0006, 0.002))
    lay(colours, part * 0.22 * ribs, (0.07, 0.0, 0.001))
    lay(colours, part * field(u, z, (0.096, 0.744), (0.150, 0.804), 0.008), (0.84, 0.001, 0.004))
    # The clear foot: smooth round the corner, then a net of prisms.
    part = 1 - step(z, SPLITS[0], 0.0008)
    lay(colours, part, (0.26, 0.28, 0.265))
    start = 0.052 + (0.7395 - z) * 0.22
    net = part * step(u, start, 0.0015)
    lay(colours, net, (0.52, 0.54, 0.54))
    lines = np.maximum(np.abs((u / 0.0058) % 1 - 0.5), np.abs((z / 0.0049) % 1 - 0.5)) * 2
    lay(colours, net * np.clip((lines - 0.30) * 2, 0, 0.90), (0.045, 0.048, 0.05))
    lay(colours, 0.6 * part * field(u, z, (0.098, 0.60), (0.150, 0.684), 0.004), (0.42, 0.44, 0.44))
    for at, wide, dark in ((SPLITS[0], 0.0022, 0.75), (SPLITS[1], 0.0030, 0.80), (SPLITS[2], 0.0016, 0.35)):  # where one part ends the other's wall is seen
        lay(colours, dark * np.exp(-((z - at) / wide) ** 2), (0.05, 0.002, 0.003))
    for away in (u, size[0] - u, HIGH - z):  # darker towards its edges
        lay(colours, 0.55 * np.exp(-(away / 0.0050) ** 2), (0.03, 0.001, 0.002))
    pictured("tail lamp picture", colours, 0.05)
    return size


def lamps():
    size = picture()
    line = outline(-0.001)
    turns = np.linspace(ALONG, AROUND, 7)
    folds = [((t, LOW + 0.004), (t, HIGH - 0.004)) for t in turns]
    panel("tail lamp", "tail lamp picture", lens, line, OUTWARDS, roll=0.0045, deep=0.022, cell=0.012, folds=folds, mirror=True, onto=lambda uv: (uv - (0, LOW)) / size)
    zs = np.linspace(LOW - 0.006, HIGH + 0.0045, 15)
    seat = rounded([(-RUBBER, LOW - 0.006), *[(float(inner(z)) + 0.0055, z) for z in zs], (-RUBBER, HIGH + 0.0045)], [0.024, 0.006, *[0.0] * 13, 0.006, 0.010], 0.02)
    panel("tail lamp seat", "black rubber", lens, seat, OUTWARDS, [grown(line, 0.0004)], roll=0.0018, deep=0.030, sunk=0.0015, cell=0.02, folds=folds, mirror=True)
    for x, z in ((0.7515, 0.990), (0.749, 0.679)):
        at = (x, AFT + 0.0004, z)
        turned("tail lamp screw hole", "dark red lamp" if z > 0.8 else "smoky", at, HINDWARDS, [(-0.002, 0.0105), (0.0002, 0.0103), (0.0010, 0.0092), (0.0004, 0.0076), (0.0002, 0.0)], 24, True)
        turned("tail lamp screw", "chrome", at, HINDWARDS, [(-0.002, 0.0042), (0.0020, 0.0040), (0.0034, 0.0026), (0.0038, 0.0)], 20, True)
