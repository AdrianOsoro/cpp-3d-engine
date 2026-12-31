"""The rounder ute's tail lamps: two bright hooks one above the other, a clear window in each, and a dark red wedge that runs on along the side."""
import numpy as np

from panels import grown, panel, rounded, sweep
from ute_8_skin import side, u_behind

FACING = (0.5, 0.8, 0)
INNER = 0.698  # where they end beside the tailgate


def on_skin(points):  # (x, z), as seen from behind, to places on the skin
    return [(float(u_behind(x)), z) for x, z in points]


WEDGE = [(3.975, 0.880), (3.947, 0.911), (3.937, 0.941), (3.945, 0.975), (4.000, 1.060), (4.060, 1.135), (4.137, 1.238), (4.176, 1.270)]  # their outer edge, (u, z), from below
ROUND = [0.03, 0.03, 0.03, 0.08, 0.3, 0.3, 0.06, 0.04]


HOOKS = (
    [(0.704, 1.255), (0.784, 1.253), (0.832, 1.209), (0.850, 1.143), (0.808, 1.109), (0.704, 1.110), (0.704, 1.133), (0.792, 1.134), (0.822, 1.153), (0.810, 1.203), (0.777, 1.230), (0.704, 1.231)],
    [(0.704, 1.088), (0.811, 1.084), (0.860, 1.046), (0.856, 0.946), (0.797, 0.903), (0.704, 0.905), (0.704, 0.930), (0.788, 0.931), (0.826, 0.958), (0.830, 1.034), (0.800, 1.059), (0.704, 1.063)])
WINDOWS = [(0.705, 1.223), (0.776, 1.220), (0.795, 1.198), (0.789, 1.155), (0.777, 1.147), (0.705, 1.147)], [(0.705, 1.050), (0.795, 1.049), (0.808, 1.036), (0.806, 0.976), (0.785, 0.956), (0.705, 0.953)]


def lamps():
    inner = float(u_behind(INNER))
    line = rounded([(inner, 0.884), *WEDGE, (inner, 1.277)], [0.008, *ROUND, 0.012], 0.012)
    hooks = [rounded(on_skin(hook), [0.004, 0.030, 0.025, 0.014, 0.020, 0.004, 0.004, 0.012, 0.012, 0.014, 0.018, 0.004], 0.008) for hook in HOOKS]
    windows = [rounded(on_skin(window), 0.006, 0.010) for window in WINDOWS]
    panel("tail lamp", "dark red lamp", side, grown(line, -0.0015), FACING, windows, roll=0.0024, deep=0.05, sunk=-0.006, cell=0.014, mirror=True)
    for hook in hooks:
        panel("tail light", "tail light", side, hook, FACING, roll=0.004, deep=0.012, sunk=-0.0105, cell=0.010, mirror=True)
    for window, amber in zip(windows, (False, True)):
        low, high = window[:, 1].min(), window[:, 1].max()
        near, far = window[:, 0].max(), window[:, 0].min()
        panel("tail lamp window", "lamp bowl", side, grown(window, 0.001), FACING, roll=0.004, deep=0.01, sunk=0.022, cell=0.012, mirror=True)
        for z in np.arange(low + 0.007, high - 0.003, 0.0085):  # prisms, and of those of the indicator amber ones
            sweep("tail lamp prism", "amber" if amber and z > low + 0.042 else "frosted", side(np.column_stack([np.linspace(near - 0.003, far + 0.005, 8), np.full(8, z)])), [(-0.012, -0.0040), (-0.012, 0.0040), (-0.0085, 0.0)], (0.55, 0.83, 0), mirror=True)
        for z in np.linspace(low, high, 4)[1:-1]:
            sweep("tail lamp bar", "chrome", side(np.column_stack([np.linspace(near - 0.001, far + 0.002, 8), np.full(8, z)])), [(-0.006, -0.0012), (0.001, -0.0012), (0.001, 0.0012), (-0.006, 0.0012)], (0.55, 0.83, 0), mirror=True)
        panel("tail lamp cover", "clear", side, grown(window, 0.0005), FACING, roll=0.001, deep=0.002, sunk=-0.006, cell=0.02, mirror=True)
    # On the wedge: a reflector where the hooks part, two small fins, and a bent light at its foot.
    mirror = rounded([(float(u_behind(0.812)), 1.0985), (4.128, 1.139), (4.079, 1.134), (4.018, 1.062), (4.112, 1.056)], 0.006, 0.01)
    panel("tail reflector", "red lamp", side, mirror, FACING, roll=0.003, deep=0.01, sunk=-0.0095, cell=0.012, mirror=True)
    foot = rounded([(3.975, 0.958), (3.985, 0.945), (4.022, 0.934), (4.050, 0.893), (4.078, 0.893), (4.066, 0.918), (4.036, 0.950), (3.990, 0.965)], 0.006, 0.008)
    panel("tail side light", "tail light", side, foot, FACING, roll=0.003, deep=0.01, sunk=-0.0090, cell=0.010, mirror=True)
    for u, z in ((4.088, 1.187), (4.035, 1.010)):
        t = np.linspace(-1, 1, 12)
        sweep("tail fin", "dark red lamp", side(np.column_stack([u + 0.024 * t, z + 0.003 * t])) + (0.0045, 0.0045, 0), [(-0.006, -0.0035), (0.003, -0.002), (0.003, 0.002), (-0.006, 0.0035)], FACING, mirror=True)
