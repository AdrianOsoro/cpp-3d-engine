"""What a round-shouldered car carries outside, whichever it is: simple mirrors, wipers, running boards, mud flaps, the dark over its wheels. See round_skin.py."""
import numpy as np

from panels import box, grown, keep, keep_ring, panel, ring, rounded, sweep

LEFT = (1, 0, 0)


def wheel_house(side, edge, middle):
    """The dark within the arch over a wheel. `edge`: the arch, `middle`: of the wheel, as places on `side`."""
    out = edge - np.array(middle)
    out = np.column_stack([np.zeros(len(out)), out / np.linalg.norm(out, axis=1)[:, None]])
    path = side(edge) - (0.030, 0, 0)
    into = -0.40 * np.sign(np.cross(np.gradient(path, axis=0)[len(path) // 2], out[len(path) // 2])[0])  # towards the middle of the car
    sweep("wheel house", "dark", path, [(0.0, 0.006), (0.0, 0.014), (into, 0.045), (into, 0.035)], out, mirror=True)


def glass_edge(screen, corner, end=0.0, straight=14, bend=10):
    """The left edge of a windscreen from its foot up, round its corner and in along its top as far as x = `end`: places on `screen`.
    `corner`: how far it reaches along the top, and as a share of the height down the side."""
    wide, tall = corner
    up, turn = np.linspace(0, 1 - tall, straight), np.linspace(0, np.pi / 2, bend)[1:]
    bent = 1 - tall + tall * np.sin(turn)
    round_ = screen.rim(bent) - wide * (1 - np.cos(turn))  # bends away from the slanting side, so that it leaves it without a kink
    line = np.array([*zip(screen.rim(up), up), *zip(round_, bent), *[(x, 1.0) for x in np.linspace(round_[-1], 0, 8)[1:]]])
    if end <= 0:
        return line
    last = int(np.argmax(line[:, 0] < end))  # the top lies lower there than in the middle of the corner
    share = (line[last - 1, 0] - end) / (line[last - 1, 0] - line[last, 0])
    return np.array([*line[:last], line[last - 1] + share * (line[last] - line[last - 1])])


def panes(screen, corner=(0.03, 0.04)):
    """The windscreen in its rubber."""
    half = glass_edge(screen, corner)
    whole = np.array([*half, *(half[-2::-1] * (-1, 1))])
    line = rounded(whole, [0.03, *[0.0] * (len(whole) - 2), 0.03], 0.05)
    ahead = (0, -1, 0.9)
    panel("screen rubber", "black rubber", screen, grown(line, -0.002), ahead, [grown(line, -0.020)], roll=0.004, deep=0.02, sunk=0.002, cell=0.06)
    panel("screen pane", "glass", screen, grown(line, -0.016), ahead, roll=0.001, deep=0.003, sunk=0.004, cell=0.05)


def cowl(screen, half, fore, deep, low):
    """The black grid at the foot of the windscreen: `half` as wide, from y = `fore` on so deep, its middle at the height `low`."""
    bow = lambda x, y: y + (screen.bow[0] - 0.015) * (x / (screen.wide[0] + 0.002)) ** 2  # noqa: E731
    lies = lambda uv: np.stack([uv[:, 0], uv[:, 1], low + 0.012 * (np.abs(uv[:, 0]) / 0.75) ** 2 + 0.10 * (uv[:, 1] - fore - 0.045 - (screen.bow[0] - 0.010) * (uv[:, 0] / (screen.wide[0] + 0.002)) ** 2)], 1)  # noqa: E731
    xs = np.linspace(-half, half, 24)
    panel("cowl", "black plastic", lies, rounded([*[(x, bow(x, fore)) for x in xs], *[(x, bow(x, fore + deep)) for x in xs[::-1]]], 0.01, 0.05), (0, 0, 1), cell=0.05)


def wipers(screen, pivots=(0.46, -0.14), lower=0.0):
    for pivot in pivots:  # they rest on the glass
        lies = screen(np.array([(pivot, 0.02), (pivot - 0.30, 0.070), (pivot - 0.02, 0.045), (pivot - 0.56, 0.085)]) - (0, lower)) + (0, -0.010, 0.013)
        sweep("wiper", "black plastic", [lies[0], (lies[0] + lies[1]) / 2 + (0, -0.006, 0.008), lies[1]], ring(0.0055, 8), (0, -1, 1))
        blade = screen(np.column_stack([np.linspace(pivot - 0.02, pivot - 0.58, 12), np.linspace(0.045, 0.085, 12) - lower])) + (0, -0.010, 0.012)
        sweep("wiper blade", "black rubber", blade, [(-0.004, -0.011), (0.004, -0.011), (0.005, 0.006), (-0.005, 0.006)], (0, -0.6, 0.8))


def aerial(y, z):
    """A low fin on the roof."""
    fin = np.array([(0, 0.0), (0.03, 0.010), (0.10, 0.034), (0.155, 0.060), (0.17, 0.060), (0.175, 0.0)]) + (y, 0)
    for k in (1, -1):
        keep("aerial", "gloss black", [(k * 0.016 * (1 - up / 0.075), at, z + up) for at, up in fin], [tuple(range(6)) if k < 0 else tuple(range(6))[::-1]])


def running_board(step, a, b, grips=None):
    """`step`: its cross-section, (x, z), from its foot within over the outer edge to its top within. From y = a to b, its ends drawn in. `grips`: the first
    and the last piece of rubber on it, and how many; none without."""
    step = np.array(step)
    ys = np.array([a - 0.10, a - 0.02, a + 0.10, *np.linspace(a + 0.2, b - 0.2, 8), b - 0.10, b + 0.02, b + 0.10])
    drawn = np.interp(ys, [a - 0.10, a + 0.12, b - 0.12, b + 0.10], [0.130, 0, 0, 0.130])
    many, few, inner = len(ys), len(step), step[0, 0] + 0.01
    places = np.stack([np.maximum(step[None, :, 0] - drawn[:, None], inner), np.repeat(ys[:, None], few, 1), np.repeat(step[None, :, 1], many, 0)], 2).reshape(-1, 3)
    faces = [(i * few + k, i * few + (k + 1) % few, (i + 1) * few + (k + 1) % few, (i + 1) * few + k) for i in range(many - 1) for k in range(few)]
    keep("step", "black plastic", places, [f[::-1] for f in faces], None, True)
    if not grips:
        return
    top, far = step[-2, 1], step[:, 0].max()
    for y in np.linspace(*grips):
        box("step grip", "black rubber", (far - 0.123, y - 0.042, top - 0.004), (far - 0.030, y + 0.042, top + 0.0075), 0.003, True)


def mirrors(middle, wide, high, arm, cap="chrome", lamp=None, long=1.0, split=-0.30, glow="amber"):
    """`middle` of the housing's fore end, half its width and height; `arm`: the three points of its foot; `lamp`: two corners of the indicator in it, of `glow`.
    `long`: how much longer than usual it is from front to back; `split`: where on its side the cap ends, 0 at the middle, 1 at the top."""
    middle = np.array(middle)
    shell = np.array([(0.0, 0.0), (0.012, 0.5), (0.04, 0.80), (0.085, 0.96), (0.117, 0.995), (0.125, 1.0)]) * (long, 1)  # backwards, and how large it is there
    t = np.linspace(0, 2 * np.pi, 40, endpoint=False)
    square = lambda c: np.sign(c) * np.abs(c) ** 0.55  # noqa: E731
    outline = lambda d, g, aside: np.column_stack([middle[0] + aside + wide * g * square(np.cos(t)) * (1 - 0.10 * np.sin(t)), np.full(40, middle[1] + d), middle[2] + high * g * square(np.sin(t))])  # noqa: E731
    ringed = [outline(d, g, 0.10 * d / long) for d, g in shell]
    keep_ring("mirror cap", cap, [r + (r - middle) * (0.018, 0, 0.018) - (0, 0.002, 0) for r in ringed[:5]], np.sin(t) > split)  # a cap ahead, black behind and below
    keep_ring("mirror", "gloss black", ringed, np.ones(40, bool))
    glass = [outline(d, g, 0.0125) for d, g in ((0.125 * long, 1.0), (0.125 * long - 0.004, 0.96), (0.125 * long - 0.007, 0.90))]
    keep_ring("mirror rim", "black plastic", glass, np.ones(40, bool), facing=1)
    plate = np.column_stack([glass[2][:, 0], np.full(40, middle[1] + 0.125 * long - 0.006), glass[2][:, 2]])
    keep("mirror glass", "mirror", plate, [tuple(range(40))], np.tile((0, 1, 0), (40, 1)), True)
    sweep("mirror arm", "black plastic", arm, ring(0.036, 20, 0.70), (0, 1, 0), mirror=True)
    if lamp:
        box("mirror lamp", glow, *lamp, 0.005, True)


def mud_flap(y, inner, outer, high, low=0.24, lean=0.10, name="flap"):
    """Behind a wheel: from x = inner to outer, from `low` up to `high` where it meets the car; it leans back by `lean` of its height."""
    line = rounded([(inner, low), (outer, low), (outer - 0.010, high - 0.04), (inner, high)], 0.02)
    for back, way, deep in ((y, -1, 0.012), (y + 0.008, 1, 0.004)):
        panel(name, "black rubber", lambda uv, back=back: np.stack([uv[:, 0], back + lean * (uv[:, 1] - 0.4), uv[:, 1]], 1), line, (0, way, 0), deep=deep, mirror=True)
