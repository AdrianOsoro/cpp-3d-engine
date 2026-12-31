"""A plain badge on the front of a car: whose car it is, it does not say. It is a stiff piece of its own, an oval that leans as the front does behind it on the
whole but does not bend with it. Laid onto the skin itself it would look dented from the side wherever the front bends behind it."""
import numpy as np

from panels import circle, panel, sweep

FORE = (0, -1, 0)


def stiff(skin, middle, half, domed=0.003):
    """The face of an oval at `middle` (x, z), `half` as wide and high: flat but for a slight dome, and nowhere behind `skin`, which it only just touches."""
    rim = np.concatenate([circle((0, 0), part, 48) * half + middle for part in (0.0, 0.5, 1.0)])
    behind = skin(rim)
    lean, high = np.polyfit(behind[:, 2], behind[:, 1], 1)
    high += (behind[:, 1] - high - lean * behind[:, 2]).min()

    def face(uv):
        out = ((uv - middle) / half) ** 2
        return np.column_stack([uv[:, 0], high + lean * uv[:, 1] + domed * (out.sum(1) - 1), uv[:, 1]])
    return face


def badge(skin, middle, half, ring, bar, deep=0.03, roll=0.006):
    """`skin`: what it stands on. `ring`: half width and height of the bright oval on it, and `bar`: half of that one's thickness and its height."""
    face = stiff(skin, middle, half)
    panel("badge", "gloss black", face, circle((0, 0), 1, 72) * half + middle, FORE, roll=roll, deep=deep, cell=0.012)
    wide, high = bar
    path = face(circle((0, 0), 1, 72) * ring + middle)
    sweep("badge ring", "chrome", path, [(-wide, -0.004), (wide, -0.004), (wide * 0.65, high), (-wide * 0.65, high)], FORE, closed=True)
