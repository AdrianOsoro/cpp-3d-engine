"""The aluminium tray of the 70 series' ute: grooved boards that fold down on hinges, latches at their corners, and behind the cab a frame of round tube with a wire
guard. Measured on photographs of an Australian car."""
import numpy as np

from panels import box, panel, ring, rounded, sweep, turned, wedge
from tub import bent
from ute_70_rear import rear

FRONT, BACK, WIDE, FLOOR, HIGH = 2.87, 4.61, 0.915, 0.955, 1.258  # y of its ends, half its width, heights of its floor and of its sides' top
LEFT, HIND = (1, 0, 0), (0, 1, 0)


def on_side(uv):  # (y, z)
    return np.stack([np.full(len(uv), WIDE), uv[:, 0], uv[:, 1]], 1)


def on_tail(uv):  # (x, z)
    return np.stack([uv[:, 0], np.full(len(uv), BACK), uv[:, 1]], 1)


def tray(axle):
    floor()
    boards()
    for y in (3.285, 4.270):
        hinge(on_side, LEFT, y, True)
    for x in (-0.47, 0.47):
        hinge(on_tail, HIND, x, False)
    latch(on_side, LEFT, BACK - 0.004, -1)
    latch(on_side, LEFT, FRONT + 0.048, 1)
    latch(on_tail, HIND, WIDE - 0.004, -1)
    frame()
    guards(axle)
    rear(BACK, FLOOR - 0.045)


def floor():
    box("tray floor", "aluminium", (-WIDE + 0.01, FRONT, FLOOR - 0.045), (WIDE - 0.01, BACK - 0.01, FLOOR), 0.006)
    for low, high, out in ((FLOOR - 0.045, FLOOR - 0.006, 0.004), (FLOOR - 0.004, FLOOR + 0.040, 0.008)):  # the rim all round, in two steps
        box("tray edge", "aluminium", (WIDE - 0.045, FRONT, low), (WIDE + out, BACK + out, high), 0.003, True)
        box("tray edge behind", "aluminium", (-WIDE + 0.04, BACK - 0.040, low), (WIDE - 0.04, BACK + out, high), 0.003)
    for y in np.linspace(FRONT + 0.15, 3.76, 4):
        box("tray bearer", "zinc", (-0.86, y - 0.02, FLOOR - 0.105), (0.86, y + 0.02, FLOOR - 0.045), 0.004)
    for a, b in ((2.975, 3.710), (3.940, 4.405)):  # rails to tie ropes to
        sweep("rope rail", "zinc", [(WIDE - 0.02, a, FLOOR - 0.080), (WIDE - 0.02, b, FLOOR - 0.080)], ring(0.013, 14), mirror=True)
        for y in np.linspace(a + 0.10, b - 0.10, 2):
            turned("rail post", "zinc", (WIDE - 0.02, y, FLOOR - 0.080), (0, 0, 1), [(0, 0.008), (0.040, 0.008)], 12, True)


def plank(a, b, thick=0.028):
    """Across a hollow plank from height `a` to `b`: (outwards, up). Fine grooves along its lower and its upper part."""
    line = [(0.0, a), (thick - 0.002, a), (thick, a + 0.002)]
    for start, many in ((a + 0.007, 5), (b - 0.032, 6)):
        for z in start + 0.0045 * np.arange(many):
            line += [(thick, z), (thick - 0.0014, z + 0.0005), (thick - 0.0014, z + 0.0016), (thick, z + 0.0021)]
    return [*line, (thick, b - 0.002), (thick - 0.002, b), (0.0, b)]


def boards():
    """Each is of three planks, with a fine line where they meet."""
    edges = np.linspace(FLOOR + 0.042, HIGH, 4)
    for a, b in zip(edges, edges[1:]):
        across = plank(a + 0.0010, b - 0.0010)
        sweep("side board", "aluminium", [(WIDE - 0.028, FRONT + 0.045, 0), (WIDE - 0.028, BACK - 0.030, 0)], across, mirror=True)
        sweep("tail board", "aluminium", [(WIDE - 0.030, BACK - 0.028, 0), (0.030 - WIDE, BACK - 0.028, 0)], across)
    edges = np.linspace(FLOOR, 1.325, 5)
    for a, b in zip(edges, edges[1:]):
        sweep("head board", "aluminium", [(0.850, FRONT + 0.030, 0), (-0.850, FRONT + 0.030, 0)], plank(a + 0.0008, b - 0.0008))
    box("head board end", "zinc", (0.845, FRONT + 0.012, FLOOR), (0.895, FRONT + 0.064, 1.330), 0.003, True)


def bolt(skin, out, u, z, far, mirror):
    turned("tray bolt", "chrome", skin(np.array([(u, z)]))[0] + np.array(out) * far, out, [(0, 0.0065), (0.0035, 0.0062), (0.0045, 0.0050), (0.0045, 0.0)], 6, mirror)


def latch(skin, out, edge, way, high=HIGH + 0.005):
    """A black channel as tall as the board that ends at `edge`, with ears at its top; `way`: to which side the board lies. In it hangs a bent lever."""
    at = lambda pairs: [(edge + way * u, z) for u, z in pairs]  # noqa: E731
    low = FLOOR + 0.046
    shape = rounded(at([(0.0, low), (0.062, low), (0.062, high - 0.082), (0.100, high - 0.078), (0.100, high), (0.0, high)]), [0.004, 0.004, 0.006, 0.012, 0.012, 0.004], 0.01)
    panel("corner latch", "black plastic", skin, shape, out, roll=0.004, deep=0.012, sunk=-0.012, cell=0.02, mirror=True)
    ridge = rounded(at([(0.006, low + 0.004), (0.024, low + 0.004), (0.024, high - 0.004), (0.006, high - 0.004)]), 0.004)
    panel("latch ridge", "black plastic", skin, ridge, out, roll=0.004, deep=0.012, sunk=-0.022, cell=0.02, mirror=True)
    for u, z in ((0.074, high - 0.036), (0.090, high - 0.036), (0.044, low + 0.052)):
        bolt(skin, out, edge + way * u, z, 0.012, True)
    if out == HIND:
        rod = bent([(0.040, high - 0.014, 0.022), (0.040, high - 0.030, 0.034), (0.034, high - 0.070, 0.040), (0.040, high - 0.105, 0.030)], 24, 4)
        line = skin(np.array([(edge + way * u, z) for u, z, _ in rod])) + np.outer(rod[:, 2], out)
        sweep("latch lever", "chrome", line, ring(0.0048, 10), LEFT, mirror=True)
        sweep("latch grip", "black rubber", line[-7:] + (0, 0.0004, 0), ring(0.0078, 12), LEFT, mirror=True)


def hinge(skin, out, u, mirror):
    """A plate on the board, two cheeks that swing out from it, and between them the knuckle about which it all turns."""
    top, axis = FLOOR + 0.128, FLOOR + 0.014
    shape = rounded([(u - 0.034, top), (u + 0.034, top), (u + 0.040, axis + 0.010), (u - 0.040, axis + 0.010)], [0.008, 0.008, 0.004, 0.004], 0.01)
    panel("tray hinge", "black plastic", skin, shape, out, roll=0.004, deep=0.012, sunk=-0.011, cell=0.02, mirror=mirror)
    along = skin(np.array([(u + 1.0, 0.0)]))[0] - skin(np.array([(u, 0.0)]))[0]
    middle = skin(np.array([(u, axis)]))[0] + np.array(out) * 0.022
    for s in (-1, 1):
        line = bent([(0.006, top - 0.022), (0.010, axis + 0.060), (0.024, axis + 0.022), (0.024, axis - 0.010)], 20, 3)
        path = skin(np.column_stack([np.full(20, u + s * 0.037), line[:, 1]])) + np.outer(line[:, 0], out)
        sweep("hinge cheek", "black plastic", path, [(-0.0055, -0.010), (0.0055, -0.010), (0.0055, 0.007), (-0.0055, 0.007)], out, mirror=mirror)
        bolt(skin, out, u + s * 0.022, top - 0.016, 0.011, mirror)
    bolt(skin, out, u, top - 0.040, 0.011, mirror)
    turned("hinge knuckle", "black plastic", middle - along * 0.034, along, [(0, 0.0), (0, 0.011), (0.068, 0.011), (0.068, 0.0)], 20, mirror)
    foot = rounded([(u - 0.022, axis + 0.004), (u + 0.022, axis + 0.004), (u + 0.020, FLOOR - 0.050), (u - 0.020, FLOOR - 0.050)], 0.005, 0.01)
    panel("hinge foot", "black plastic", skin, foot, out, roll=0.004, deep=0.012, sunk=-0.018, cell=0.02, mirror=mirror)
    bolt(skin, out, u, FLOOR - 0.026, 0.018, mirror)


def frame():
    """One bent tube from side to side, two flat posts under it, and on these a guard of wire before the cab's window."""
    y = FRONT + 0.028
    tube = bent([(0.872, FLOOR), (0.872, 1.620), (0.700, 2.000), (-0.700, 2.000), (-0.872, 1.620), (-0.872, FLOOR)], 170, 16)
    sweep("rack", "aluminium", np.stack([tube[:, 0], np.full(len(tube), y), tube[:, 1]], 1), ring(0.031, 24), HIND)
    box("rack post", "aluminium", (0.420, y - 0.016, 1.310), (0.498, y + 0.012, 1.975), 0.003, True)
    loop = bent([(0.415, 2.022), (0.420, 2.052), (0.500, 2.052), (0.505, 2.022)], 20, 3)  # to tie to
    sweep("rack loop", "zinc", np.stack([loop[:, 0], np.full(20, y), loop[:, 1]], 1), ring(0.005, 10), HIND, mirror=True)
    y += 0.024
    low, bend, high, foot, top = 1.365, 1.540, 1.860, 0.735, 0.590
    half = lambda z: np.interp(z, (low, bend, high), (foot, foot - 0.012, top))  # noqa: E731
    line = rounded([(-foot, low), (foot, low), (half(bend), bend), (top, high), (-top, high), (-half(bend), bend)], [0.006, 0.006, 0.05, 0.03, 0.03, 0.05], 0.02)
    sweep("guard frame", "zinc", np.stack([line[:, 0], np.full(len(line), y), line[:, 1]], 1), [(-0.011, -0.004), (0.011, -0.004), (0.011, 0.012), (-0.011, 0.012)], HIND, closed=True)
    for z in np.linspace(low, high, 8)[1:-1]:
        sweep("guard wire", "zinc", [(-half(z), y + 0.006, z), (half(z), y + 0.006, z)], ring(0.0030, 8))
    for x in np.linspace(-0.72, 0.72, 9)[1:-1]:
        up = high if abs(x) < top else np.interp(abs(x), (top, half(bend)), (high, bend))
        sweep("guard wire", "zinc", [(x, y, low), (x, y, up)], ring(0.0030, 8), HIND)


def slope(name, high, low, thick, inner=0.585, outer=0.872, stuff="black plastic"):
    """A flat plate as wide as the tyre between two places (y, z), on both sides of the car."""
    high, low = np.array(high), np.array(low)
    way = (high - low) / np.linalg.norm(high - low)
    out = np.array([-way[1], way[0]]) * thick / 2
    end = lambda x: [(x, *(low - out)), (x, *(low + out)), (x, *(high + out)), (x, *(high - out))]  # noqa: E731
    wedge(name, stuff, end(outer), end(inner), min(0.004, 0.3 * thick), mirror=True)


def guards(axle):
    """No arches but flat plates: a slope before the wheel, one behind it with pressed ribs, and a flap bolted to that."""
    slope("guard before the wheel", (axle - 0.245, 0.915), (axle - 0.435, 0.585), 0.014)
    slope("guard's rib", (axle - 0.258, 0.905), (axle - 0.446, 0.580), 0.030, 0.845, 0.880)
    slope("guard at the cab", (axle - 0.400, 0.795), (axle - 0.575, 0.505), 0.016, 0.60, 0.884)
    slope("guard behind the wheel", (axle + 0.300, 0.905), (axle + 0.430, 0.575), 0.014)
    for a, b in ((0.590, 0.605), (0.665, 0.685), (0.770, 0.790), (0.845, 0.880)):
        slope("guard's rib", (axle + 0.306, 0.905), (axle + 0.436, 0.580), 0.028, a, b)
    slope("rear flap", (axle + 0.426, 0.610), (axle + 0.470, 0.285), 0.010, stuff="black rubber")
    slope("flap's edge", (axle + 0.4335, 0.596), (axle + 0.4365, 0.574), 0.018)
    for x in (0.62, 0.73, 0.84):
        turned("flap bolt", "chrome", (x, axle + 0.443, 0.588), (0, 0.99, 0.13), [(0, 0.0070), (0.004, 0.0066), (0.005, 0.0)], 6, True)
