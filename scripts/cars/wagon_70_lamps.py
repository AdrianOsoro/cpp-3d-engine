"""The tail lamps of the 70 series' wagon: straight boxes let into the body's corners, with their outer corners cut off. From above: dark red, ribbed red, red
with a reflector, and at the foot clear glass with prisms. The indicators are in the bumper. Traced in photographs from behind, from the side and from between."""
import numpy as np

from panels import grown, panel, rounded, sweep, turned

FORE, AFT = 3.642, 3.727  # y of the box's ends
LOW, HIGH = 0.664, 1.017
INNER = 0.727  # x of its edge beside the door
OUTLINE = [(INNER, LOW), (0.808, LOW), (0.8385, 0.738), (0.8385, 0.967), (0.817, HIGH), (INNER, HIGH)]
HINDWARDS = (0, 1, 0)


def flat(y):
    return lambda xz: np.column_stack([xz[:, 0], np.full(len(xz), y), xz[:, 1]])


def outer(z, inset=0.0):  # x of the box's outer edge at this height
    return np.interp(z, [LOW, 0.738, 0.967, HIGH], [0.808, 0.8385, 0.8385, 0.817]) - inset


def slab(name, stuff, low, high, aft=AFT, fore=FORE + 0.012, inset=0.0, inner=INNER + 0.0055, roll=0.0035):
    """The part of the box between two heights."""
    turns = [z for z in (0.738, 0.967) if low + 0.004 < z < high - 0.004]
    line = [(inner, low), *[(float(outer(z, inset)), z) for z in (low, *turns, high)], (inner, high)]
    panel(name, stuff, flat(aft), rounded(line, 0.002), HINDWARDS, roll=roll, deep=aft - fore, cell=0.015, mirror=True)


def lamps():
    whole = rounded(OUTLINE, 0.005)
    panel("tail lamp frame", "black plastic", flat(AFT - 0.006), grown(whole, -0.004), HINDWARDS, roll=0.002, deep=AFT - 0.006 - FORE, cell=0.02, mirror=True)
    panel("tail lamp rim", "gloss black", flat(FORE + 0.013), grown(whole, 0.0025), HINDWARDS, roll=0.003, deep=0.016, cell=0.02, mirror=True)
    slab("tail lamp foot", "lamp prisms", LOW + 0.005, 0.7385)
    slab("tail lamp low", "red lamp", 0.7405, 0.8095)
    slab("tail lamp middle", "red lamp", 0.8125, 0.9240)
    slab("tail lamp high", "dark red lamp", 0.9250, HIGH - 0.005)
    panel("tail lamp reflector", "red reflector", flat(AFT + 0.0006), rounded([(0.740, 0.746), (0.798, 0.746), (0.798, 0.800), (0.740, 0.800)], 0.003), HINDWARDS, roll=0.001, deep=0.003, mirror=True)
    glow = rounded([(0.750, 0.862), (0.806, 0.862), (0.806, 0.892), (0.750, 0.892)], 0.012)  # the bulb behind the ribs
    panel("tail lamp's bulb", "red reflector", flat(AFT + 0.0003), glow, HINDWARDS, roll=0.0005, deep=0.002, mirror=True)
    ridge = [(-0.0012, -0.001), (0.0012, -0.001), (0.0, 0.0009)]
    for x in np.arange(INNER + 0.012, 0.829, 0.0048):
        sweep("tail lamp rib", "red lamp", [(x, AFT, z) for z in (0.8165, 0.868, 0.9200)], ridge, HINDWARDS, mirror=True)
    for z in np.arange(LOW + 0.012, 0.733, 0.0072):
        sweep("prism line", "chrome", [(x, AFT, z) for x in np.linspace(INNER + 0.011, float(outer(z, 0.007)), 4)], ridge, HINDWARDS, mirror=True)
    for x in np.arange(INNER + 0.017, 0.822, 0.0082):
        top = 0.7335
        low = max(LOW + 0.010, 0.738 - (0.8385 - 0.012 - x) * 0.074 / 0.0305)
        if top - low > 0.012:
            sweep("prism line", "chrome", [(x, AFT, low), (x, AFT, top)], ridge, HINDWARDS, mirror=True)
    for x, z in ((0.7515, 0.990), (0.749, 0.679)):
        turned("tail lamp screw hole", "dark", (x, AFT, z), HINDWARDS, [(-0.002, 0.0075), (0.0012, 0.0075), (0.0012, 0.0)], 16, True)
        turned("tail lamp screw", "satin", (x, AFT, z), HINDWARDS, [(-0.002, 0.0045), (0.0026, 0.0045), (0.0026, 0.0)], 12, True)
