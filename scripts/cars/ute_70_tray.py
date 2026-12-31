"""The aluminium tray of the 70 series' ute, with sides that fold down, the rack behind the cab, and what is below it: guards on slopes, lamps, the tow bar.
Measured on photographs of an Australian car."""
import numpy as np

from panels import box, panel, ring, rounded, sweep, turned, wedge

FRONT, BACK, WIDE, FLOOR, HIGH = 2.87, 4.61, 0.915, 0.955, 1.258  # y of its ends, half its width, heights of its floor and of its sides' top


def tray(axle):
    floor()
    boards()
    ironwork()
    rack()
    guards(axle)
    tail()


def floor():
    box("tray floor", "alloy", (-WIDE + 0.01, FRONT, FLOOR - 0.045), (WIDE - 0.01, BACK, FLOOR), 0.006)
    box("tray edge", "alloy", (WIDE - 0.045, FRONT, FLOOR - 0.022), (WIDE + 0.006, BACK, FLOOR + 0.040), 0.005, True)
    for y in np.linspace(FRONT + 0.15, BACK - 0.12, 6):
        box("tray bearer", "alloy", (-0.86, y - 0.02, FLOOR - 0.105), (0.86, y + 0.02, FLOOR - 0.045), 0.004)
    for a, b in ((2.975, 3.710), (3.940, 4.405)):  # rails to tie ropes to
        sweep("rope rail", "alloy", [(WIDE - 0.02, a, FLOOR - 0.050), (WIDE - 0.02, b, FLOOR - 0.050)], ring(0.011, 14), mirror=True)
        for y in np.linspace(a + 0.10, b - 0.10, 2):
            box("rail post", "alloy", (WIDE - 0.030, y - 0.009, FLOOR - 0.052), (WIDE - 0.010, y + 0.009, FLOOR - 0.015), 0.003, True)


def boards():
    """Each side is of three smooth hollow planks, with a fine line where they meet and a lip along the top."""
    low = FLOOR + 0.042
    edges = np.linspace(low, HIGH, 4)
    for a, b in zip(edges, edges[1:]):
        box("side board", "alloy", (WIDE - 0.028, FRONT + 0.045, a + 0.0008), (WIDE, BACK - 0.030, b - 0.0008), 0.0025, True)
        box("tail board", "alloy", (-WIDE + 0.03, BACK - 0.028, a + 0.0008), (WIDE - 0.03, BACK, b - 0.0008), 0.0025)
    for z in edges[1:3]:
        box("board line", "alloy", (WIDE - 0.002, FRONT + 0.046, z + 0.008), (WIDE + 0.0025, BACK - 0.031, z + 0.013), 0.001, True)
        box("tail board line", "alloy", (-WIDE + 0.031, BACK - 0.002, z + 0.008), (WIDE - 0.031, BACK + 0.0025, z + 0.013), 0.001)
    box("board lip", "alloy", (WIDE - 0.032, FRONT + 0.045, HIGH - 0.010), (WIDE + 0.004, BACK - 0.030, HIGH), 0.003, True)
    box("tail board lip", "alloy", (-WIDE + 0.03, BACK - 0.032, HIGH - 0.010), (WIDE - 0.03, BACK + 0.004, HIGH), 0.003)


def ironwork():
    """Black hinges, and black latches at the corners."""
    for y in (3.285, 4.270):
        box("hinge plate", "black plastic", (WIDE - 0.002, y - 0.046, FLOOR + 0.028), (WIDE + 0.008, y + 0.046, FLOOR + 0.115), 0.004, True)
        box("hinge arm", "black plastic", (WIDE + 0.004, y - 0.030, FLOOR - 0.012), (WIDE + 0.024, y + 0.030, FLOOR + 0.075), 0.007, True)
        turned("hinge bolt", "satin", (WIDE + 0.008, y, FLOOR + 0.096), (1, 0, 0), [(0, 0.007), (0.003, 0.006), (0.003, 0.0)], 12, True)
    for y in (FRONT + 0.066, BACK - 0.044):
        box("corner latch", "black plastic", (WIDE - 0.002, y - 0.016, FLOOR + 0.050), (WIDE + 0.008, y + 0.016, HIGH + 0.002), 0.004, True)
        box("latch lever", "black plastic", (WIDE + 0.004, y - 0.030, HIGH - 0.066), (WIDE + 0.018, y + 0.030, HIGH - 0.020), 0.006, True)
        turned("latch bolt", "satin", (WIDE + 0.008, y, FLOOR + 0.085), (1, 0, 0), [(0, 0.006), (0.003, 0.005), (0.003, 0.0)], 12, True)
    for x in (-0.55, 0.0, 0.55):
        box("tail hinge", "black plastic", (x - 0.040, BACK - 0.002, FLOOR - 0.010), (x + 0.040, BACK + 0.014, FLOOR + 0.090), 0.006)


def rack():
    """Two uprights bent in at the top, and bars before the cab's window."""
    y = FRONT + 0.03
    half = np.array([(0.80, FLOOR), (0.80, 1.55), (0.755, 1.90), (0.66, 1.985), (0.0, 1.985)])
    whole = rounded(np.concatenate([half[:-1], half[-2::-1] * (-1, 1)]), [0, 0.2, 0.09, 0.05, 0.05, 0.09, 0.2, 0], 0.03)
    whole = np.roll(whole, -int(np.argmin(np.linalg.norm(whole - (0.80, FLOOR), axis=1))), 0)
    whole = whole[whole[:, 1] > FLOOR + 1e-6]
    sweep("rack", "alloy", np.stack([whole[:, 0], np.full(len(whole), y), whole[:, 1]], 1), [(-0.022, -0.020), (0.022, -0.020), (0.022, 0.020), (-0.022, 0.020)], (0, 1, 0))
    box("rack bar", "alloy", (-0.79, y - 0.018, 1.300), (0.79, y + 0.018, 1.340), 0.005)
    for x in (-0.52, -0.26, 0.0, 0.26, 0.52):
        box("rack rod", "alloy", (x - 0.010, y - 0.010, 1.335), (x + 0.010, y + 0.010, 1.97), 0.004)
    wave = lambda uv: np.stack([uv[:, 0], y + 0.006 + 0.004 * np.cos(uv[:, 1] * 2 * np.pi / 0.08), uv[:, 1]], 1)  # noqa: E731
    panel("head board", "alloy", wave, rounded([(-0.78, FLOOR), (0.78, FLOOR), (0.78, 1.305), (-0.78, 1.305)], 0.004), (0, 1, 0), cell=0.02)


def slope(name, high, low, thick, inner=0.585, outer=0.872, stuff="black plastic"):
    """A flat plate as wide as the tyre between two places (y, z), on both sides of the car."""
    high, low = np.array(high), np.array(low)
    way = (high - low) / np.linalg.norm(high - low)
    out = np.array([-way[1], way[0]]) * thick / 2
    end = lambda x: [(x, *(low - out)), (x, *(low + out)), (x, *(high + out)), (x, *(high - out))]  # noqa: E731
    wedge(name, stuff, end(outer), end(inner), min(0.004, 0.3 * thick), mirror=True)


def guards(axle):
    """No arches but flat plates: a slope before the wheel, one behind it, and a flap that hangs from that."""
    slope("guard before the wheel", (axle - 0.245, 0.915), (axle - 0.435, 0.585), 0.014)
    slope("guard's rib", (axle - 0.258, 0.905), (axle - 0.446, 0.580), 0.030, 0.845, 0.880)
    slope("guard at the cab", (axle - 0.400, 0.795), (axle - 0.575, 0.505), 0.016, 0.60, 0.884)
    slope("guard behind the wheel", (axle + 0.300, 0.905), (axle + 0.430, 0.575), 0.014)
    slope("guard's rib", (axle + 0.310, 0.905), (axle + 0.442, 0.575), 0.030, 0.845, 0.880)
    slope("rear flap", (axle + 0.426, 0.600), (axle + 0.470, 0.285), 0.010, stuff="black rubber")


def tail():
    box("lamp board", "black plastic", (-0.90, BACK - 0.075, FLOOR - 0.165), (0.90, BACK - 0.035, FLOOR - 0.048), 0.008)
    for a, b, stuff in ((0.60, 0.70, "white lamp"), (0.70, 0.79, "amber"), (0.79, 0.885, "red lamp")):
        box("rear lamp", stuff, (a + 0.001, BACK - 0.045, FLOOR - 0.150), (b - 0.001, BACK - 0.018, FLOOR - 0.065), 0.006, True)
    box("rear plate", "plate", (-0.186, BACK - 0.036, FLOOR - 0.172), (0.186, BACK - 0.028, FLOOR - 0.048), 0.003)
    sweep("tow bar", "black plastic", [(-0.55, BACK - 0.12, 0.60), (0.55, BACK - 0.12, 0.60)], [(-0.035, -0.035), (0.035, -0.035), (0.035, 0.035), (-0.035, 0.035)])
    box("tow tongue", "black plastic", (-0.035, BACK - 0.14, 0.555), (0.035, BACK + 0.07, 0.585), 0.004)
    turned("tow ball", "chrome", (0, BACK + 0.035, 0.585), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)
