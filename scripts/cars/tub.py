"""What any ute has behind its cab: the inside of its tub, and the ball to tow with."""
import numpy as np

from panels import box, sweep, turned


def inner_tub(front, back, floor, high, axle, wide=0.80):
    """Lined in black, with boxes over the wheels. `front` and `back`: its ends; `floor` and `high`: from where to where it reaches; `wide`: half its front wall."""
    box("tub floor", "black plastic", (-0.76, front + 0.02, floor - 0.03), (0.76, back, floor), 0.005)
    for y in np.linspace(front + 0.12, back - 0.07, 14):
        box("tub floor rib", "black plastic", (-0.52, y - 0.028, floor - 0.01), (0.52, y + 0.028, floor + 0.010), 0.006)
    box("tub wall", "black plastic", (0.735, front + 0.02, floor - 0.02), (0.775, back, high - 0.004), 0.01, True)
    box("wheel box", "black plastic", (0.56, axle - 0.44, floor - 0.02), (0.76, axle + 0.44, floor + 0.16), 0.05, True)
    box("tub front", "paint", (-wide, front, 0.80), (wide, front + 0.030, high + 0.006), 0.008)
    box("tub front cover", "black plastic", (0.02 - wide, front + 0.028, floor), (wide - 0.02, front + 0.045, high - 0.02), 0.008)
    box("under the tub", "dark", (-0.72, front + 0.05, 0.72), (0.72, back - 0.07, 0.82), 0.02)


def tow_ball(y, z):
    sweep("tow bar", "black plastic", [(-0.50, y, z), (0.50, y, z)], [(-0.035, -0.035), (0.035, -0.035), (0.035, 0.035), (-0.035, 0.035)])
    box("tow tongue", "black plastic", (-0.035, y, z - 0.045), (0.035, y + 0.24, z - 0.015), 0.004)
    turned("tow ball", "chrome", (0, y + 0.205, z - 0.015), (0, 0, 1), [(0, 0.016), (0.022, 0.014), (0.030, 0.020), (0.045, 0.025), (0.060, 0.020), (0.070, 0.0)], 24)


def bent(line, many=70, rounds=10):
    """A tube's middle line from its corners: evenly spaced points, its bends rounded the more the more `rounds` it gets."""
    line = np.asarray(line, float)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    path = np.stack([np.interp(np.linspace(0, along[-1], many), along, line[:, k]) for k in range(line.shape[1])], 1)
    for _ in range(rounds):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    return path
