"""The skin of a mid-sized sedan, the eighth of its line: one surface from the middle of the nose along the side to the middle of the tail, and upwards
over the wings and round the posts to the edges of the glass. Its measures were read off three photographs whose cameras were worked out together from the
wheels and from places that are in more than one of them, to about 1 cm.

u goes along the line round the car as seen from above; at the sides it is y, metres behind the front axle. v is the height up to 0.55 m, and from there
the way along the skin: up_to() finds it for a height."""
import numpy as np

from nets import Net, bell, sections, tied
from s70_skin import table

GAP = 0.0022  # each panel ends this far before the line between two
AXLES, TYRE, WIDE, RIM = 2.825, 0.334, 0.232, 0.2415
HALF = 0.920
NOSE, TAIL = -0.945, 3.930
BEGINS = 0.55


# The line round the car -----------------------------------------------------------------------------------------------------------------------------------
def line_round():
    ahead = [(0, NOSE), (0.20, -0.937), (0.40, -0.900), (0.55, -0.842), (0.68, -0.752), (0.78, -0.640), (0.850, -0.505), (0.890, -0.38), (0.912, -0.24), (HALF, -0.08)]
    behind = [(HALF, 3.00), (0.910, 3.18), (0.893, 3.35), (0.869, 3.49), (0.838, 3.60), (0.785, 3.71), (0.700, 3.795), (0.550, 3.862), (0.300, 3.915), (0, TAIL)]
    whole = np.array([(-ahead[1][0], ahead[1][1]), *ahead, *behind, (-behind[-2][0], behind[-2][1])], float)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(whole, axis=0), axis=1))])
    fine = np.arange(0, along[-1], 0.002)
    dense = bell(np.stack([np.interp(fine, along, whole[:, k]) for k in (0, 1)], 1), 0.06, 0.002)
    first, last = int(np.argmin(np.abs(dense[:200, 0]))), len(dense) - 200 + int(np.argmin(np.abs(dense[-200:, 0])))
    way = np.gradient(dense, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    u = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
    side = int(np.argmin(np.abs(dense[:, 1])))  # there u is y
    u = u - u[side] + dense[side, 1]
    return u, dense, np.stack([way[:, 1], -way[:, 0]], 1), float(u[first]), float(u[last])


U, LINE, OUT, AHEAD, BEHIND = line_round()


def u_at(x):  # on the nose: where the line is so far from the middle
    front = (U < 0) & (U >= AHEAD - 0.01)
    return np.interp(np.abs(x), LINE[front, 0], U[front])


def u_behind(x):  # and on the tail
    back = (U > 3.0) & (U <= BEHIND + 0.01)
    return np.interp(-np.abs(x), -LINE[back, 0], U[back])


# Its sections ---------------------------------------------------------------------------------------------------------------------------------------------
# (u, (how far within that line, height) of: foot, low, below the middle, middle, above it, crease, over it, shoulder, belt, rail, edge, beyond)
STATIONS = [
    (AHEAD, [(0.060, 0.165), (0.004, 0.205), (0.022, 0.330), (0.008, 0.480), (0.000, 0.560), (0.020, 0.640), (0.050, 0.715), (0.082, 0.775), (0.130, 0.808), (0.180, 0.830), (0.240, 0.850), (0.320, 0.870)]),
    (u_at(0.30), [(0.060, 0.165), (0.004, 0.205), (0.022, 0.330), (0.008, 0.480), (0.000, 0.560), (0.024, 0.640), (0.054, 0.710), (0.084, 0.768), (0.128, 0.800), (0.180, 0.822), (0.240, 0.842), (0.320, 0.862)]),
    (u_at(0.60), [(0.050, 0.170), (0.000, 0.210), (0.020, 0.330), (0.006, 0.470), (0.000, 0.560), (0.030, 0.650), (0.056, 0.705), (0.078, 0.755), (0.115, 0.785), (0.165, 0.808), (0.230, 0.828), (0.310, 0.848)]),
    (u_at(0.80), [(0.040, 0.175), (0.004, 0.215), (0.012, 0.330), (0.004, 0.470), (0.000, 0.560), (0.016, 0.660), (0.036, 0.715), (0.060, 0.765), (0.090, 0.795), (0.135, 0.820), (0.200, 0.840), (0.280, 0.858)]),
    (-0.42, [(0.030, 0.175), (0.006, 0.215), (0.006, 0.330), (0.002, 0.470), (0.000, 0.580), (0.013, 0.680), (0.028, 0.735), (0.040, 0.790), (0.066, 0.825), (0.100, 0.853), (0.160, 0.876), (0.240, 0.894)]),
    (-0.25, [(0.030, 0.175), (0.010, 0.215), (0.004, 0.330), (0.000, 0.470), (0.000, 0.610), (0.012, 0.700), (0.032, 0.760), (0.050, 0.817), (0.078, 0.855), (0.112, 0.881), (0.172, 0.904), (0.252, 0.922)]),
    (0.00, [(0.040, 0.175), (0.015, 0.215), (0.004, 0.330), (0.000, 0.500), (0.000, 0.660), (0.010, 0.735), (0.030, 0.790), (0.060, 0.845), (0.088, 0.887), (0.118, 0.915), (0.178, 0.939), (0.260, 0.955)]),
    (0.22, [(0.060, 0.175), (0.034, 0.240), (0.018, 0.350), (0.006, 0.500), (0.010, 0.650), (0.030, 0.775), (0.050, 0.830), (0.080, 0.885), (0.112, 0.930), (0.147, 0.962), (0.200, 0.980), (0.280, 0.990)]),
    (0.47, [(0.072, 0.170), (0.052, 0.260), (0.029, 0.365), (0.015, 0.510), (0.022, 0.653), (0.036, 0.783), (0.051, 0.828), (0.098, 0.892), (0.131, 0.955), (0.150, 0.980), (0.176, 1.018), (0.230, 1.050)]),
    (0.90, [(0.072, 0.180), (0.051, 0.262), (0.038, 0.375), (0.022, 0.510), (0.020, 0.650), (0.035, 0.806), (0.048, 0.835), (0.084, 0.880), (0.122, 0.928), (0.218, 1.187), (0.282, 1.262), (0.340, 1.310)]),
    (1.30, [(0.073, 0.187), (0.050, 0.270), (0.044, 0.385), (0.026, 0.510), (0.022, 0.650), (0.036, 0.825), (0.048, 0.852), (0.074, 0.892), (0.126, 0.947), (0.286, 1.336), (0.360, 1.388), (0.430, 1.408)]),
    (1.70, [(0.074, 0.193), (0.048, 0.280), (0.048, 0.393), (0.029, 0.510), (0.023, 0.650), (0.038, 0.842), (0.048, 0.868), (0.068, 0.900), (0.128, 0.967), (0.316, 1.380), (0.390, 1.418), (0.460, 1.430)]),
    (2.10, [(0.070, 0.198), (0.042, 0.286), (0.034, 0.400), (0.022, 0.510), (0.020, 0.655), (0.036, 0.858), (0.048, 0.884), (0.072, 0.918), (0.134, 0.983), (0.316, 1.376), (0.398, 1.416), (0.470, 1.428)]),
    (2.42, [(0.055, 0.200), (0.026, 0.290), (0.014, 0.405), (0.016, 0.510), (0.018, 0.660), (0.034, 0.868), (0.048, 0.900), (0.076, 0.940), (0.146, 0.998), (0.300, 1.333), (0.405, 1.392), (0.475, 1.404)]),
    (2.70, [(0.040, 0.200), (0.012, 0.290), (0.000, 0.405), (0.000, 0.550), (0.008, 0.700), (0.038, 0.855), (0.058, 0.905), (0.096, 0.960), (0.146, 1.010), (0.206, 1.112), (0.400, 1.342), (0.470, 1.362)]),
    (2.98, [(0.035, 0.200), (0.012, 0.290), (0.000, 0.405), (0.000, 0.560), (0.010, 0.720), (0.054, 0.852), (0.080, 0.905), (0.110, 0.945), (0.138, 0.993), (0.197, 1.078), (0.269, 1.213), (0.322, 1.268)]),
    (3.25, [(0.045, 0.210), (0.018, 0.290), (0.008, 0.410), (0.004, 0.560), (0.024, 0.720), (0.058, 0.845), (0.080, 0.898), (0.108, 0.938), (0.140, 0.992), (0.194, 1.046), (0.260, 1.134), (0.310, 1.180)]),
    (3.42, [(0.055, 0.225), (0.022, 0.300), (0.008, 0.420), (0.000, 0.560), (0.024, 0.720), (0.052, 0.840), (0.070, 0.895), (0.080, 0.947), (0.122, 0.987), (0.168, 1.020), (0.203, 1.052), (0.248, 1.072)]),
    (3.60, [(0.070, 0.250), (0.030, 0.320), (0.010, 0.430), (0.000, 0.560), (0.024, 0.710), (0.044, 0.830), (0.054, 0.890), (0.058, 0.945), (0.084, 0.978), (0.116, 0.998), (0.157, 1.008), (0.207, 1.016)]),
    (u_behind(0.70), [(0.090, 0.270), (0.040, 0.340), (0.012, 0.440), (0.000, 0.560), (0.024, 0.700), (0.050, 0.820), (0.062, 0.880), (0.070, 0.930), (0.082, 0.968), (0.106, 0.992), (0.150, 1.006), (0.210, 1.015)]),
    (u_behind(0.45), [(0.100, 0.270), (0.050, 0.340), (0.016, 0.440), (0.000, 0.560), (0.020, 0.690), (0.060, 0.800), (0.082, 0.875), (0.086, 0.950), (0.076, 1.010), (0.078, 1.035), (0.110, 1.043), (0.170, 1.044)]),
    (BEHIND, [(0.110, 0.270), (0.055, 0.340), (0.018, 0.440), (0.000, 0.560), (0.018, 0.680), (0.064, 0.790), (0.086, 0.870), (0.082, 0.960), (0.062, 1.030), (0.066, 1.056), (0.100, 1.062), (0.160, 1.060)]),
]
CREASE = table([(-0.30, 0.770), (0.285, 0.780), (0.47, 0.785), (0.95, 0.808), (1.40, 0.831), (1.85, 0.846), (2.31, 0.866), (2.76, 0.889), (3.03, 0.906)], 0.05)


def round_at(u):
    return tuple(np.interp(u, U, column) for column in (LINE[:, 0], LINE[:, 1], OUT[:, 0], OUT[:, 1]))


def build():
    step = 0.0125
    u = np.arange(AHEAD - 0.10, BEHIND + 0.10, step)
    v = np.arange(0.12, 1.62, step)
    mirrored = np.where(u < AHEAD, 2 * AHEAD - u, np.where(u > BEHIND, 2 * BEHIND - u, u))  # over the middle to the other side
    order = np.argsort(mirrored)
    made = np.empty((len(u), len(v), 2))
    made[order] = sections(STATIONS, mirrored[order], v, 0.050, 0.011, BEGINS)
    x, y, nx, ny = round_at(np.clip(u, U[0], U[-1]))
    # Below the crease in the doors the steel goes in a little: a line that catches the light, and fades before the wheels.
    strong = np.clip((u - 0.10) / 0.25, 0, 1) * np.clip((3.05 - u) / 0.45, 0, 1)
    under = CREASE(u)[:, None] - made[..., 1]
    dent = 0.0045 * strong[:, None] * np.where(under > 0, np.exp(-np.abs(under) / 0.045) * np.clip(under / 0.012, 0, 1), 0)
    by = made[..., 0] + dent
    return u, v, Net(u[0], v[0], step, np.stack([x[:, None] - nx[:, None] * by, y[:, None] - ny[:, None] * by, made[..., 1]], 2))


_, V, skin = build()


def up_to(points):
    """(u, height) to the skin's (u, v), for lines that are known by their height."""
    points = np.asarray(points, float)
    high = np.stack([skin(np.column_stack([points[:, 0], np.full(len(points), v)]))[:, 2] for v in V], 1)
    high = np.maximum.accumulate(high, 1) + np.arange(len(V)) * 1e-9
    return np.column_stack([points[:, 0], [np.interp(z, h, V) for z, h in zip(points[:, 1], high)]])


def nose(back=0.0):  # (a, v): a is the way from the middle of the nose, to both sides
    def ahead(uv):
        at = skin(np.column_stack([AHEAD + np.abs(uv[:, 0]), uv[:, 1]]))
        return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))]) + (0, back, 0)
    return ahead


def tail(back=0.0):  # and the same behind
    def behind(uv):
        at = skin(np.column_stack([BEHIND - np.abs(uv[:, 0]), uv[:, 1]]))
        return at * np.column_stack([np.where(uv[:, 0] < 0, -1, 1), np.ones((len(at), 2))]) + (0, back, 0)
    return behind


# Glass, roof, bonnet and boot lid, each between lines that lie on that skin -------------------------------------------------------------------------------
def spanned(middle, edge, bent):
    """A surface from a line in the middle of the car to one at its side, `edge`; both in as many places, from one end to the other. `bent`: how far out
    it stays level before it bends down. Takes (x, way along the middle line), and gives the middle line's length as well."""
    middle, edge = np.asarray(middle, float), np.asarray(edge, float)
    way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(middle, axis=0), axis=1))])
    fine = np.linspace(-0.1, way[-1] + 0.1, 400)

    def line(points):
        ends = [points[0] - (points[1] - points[0]) * 0.1 / (way[1] - way[0]), *points, points[-1] + (points[-1] - points[-2]) * 0.1 / (way[-1] - way[-2])]
        return bell(np.stack([np.interp(fine, [-0.1, *way, way[-1] + 0.1], [p[k] for p in ends]) for k in range(points.shape[1])], 1), 0.02, fine[1] - fine[0])

    inner, outer = line(middle), line(edge)

    def surface(xt):
        x, t = xt[:, 0], xt[:, 1]
        a = np.stack([np.interp(t, fine, inner[:, k]) for k in (0, 1)], 1)
        b = np.stack([np.interp(t, fine, outer[:, k]) for k in (0, 1, 2)], 1)
        part = np.abs(x / b[:, 0])[:, None] ** bent
        return np.column_stack([x, a + (b[:, 1:] - a) * part])
    surface.wide = lambda t: np.interp(t, fine, outer[:, 0])
    surface.long = float(way[-1])
    return surface


# (x, y, z) along the posts beside the windscreen; and (y, z) on the middle of the pane
POST = [(0.787, 0.376, 0.974), (0.744, 0.479, 1.018), (0.715, 0.592, 1.085), (0.677, 0.732, 1.165), (0.640, 0.872, 1.247), (0.600, 0.985, 1.307), (0.563, 1.086, 1.352)]
screen = spanned([(0.115, 0.985), (0.245, 1.052), (0.375, 1.117), (0.520, 1.186), (0.675, 1.257), (0.815, 1.318), (0.945, 1.369)], POST, 2.1)
BACK_POST = [(0.500, 2.762, 1.338), (0.592, 2.800, 1.282), (0.634, 2.920, 1.228), (0.648, 3.060, 1.183), (0.648, 3.200, 1.139), (0.636, 3.310, 1.107), (0.613, 3.385, 1.086)]
back_glass = spanned([(2.870, 1.340), (2.960, 1.306), (3.060, 1.266), (3.165, 1.222), (3.270, 1.177), (3.370, 1.133), (3.440, 1.102)], BACK_POST, 2.6)
ROOF_MIDDLE = table([(0.945, 1.369), (1.07, 1.398), (1.30, 1.424), (1.55, 1.438), (1.80, 1.441), (2.05, 1.438), (2.35, 1.420), (2.62, 1.387), (2.87, 1.340)], 0.06)
DITCH = [(0.950, 0.567, 1.325), (1.086, 0.563, 1.352), (1.30, 0.555, 1.392), (1.50, 0.545, 1.410), (1.75, 0.535, 1.418), (2.10, 0.525, 1.414), (2.42, 0.515, 1.390), (2.60, 0.507, 1.365), (2.762, 0.500, 1.338), (2.870, 0.496, 1.314)]
roof_wide, roof_side = table([(y, x) for y, x, _ in DITCH], 0.05), table([(y, z) for y, _, z in DITCH], 0.05)


def roof(uv):  # (x, y)
    part = np.abs(uv[:, 0] / roof_wide(uv[:, 1])) ** 2.4
    middle = ROOF_MIDDLE(uv[:, 1])
    return np.column_stack([uv, middle + (roof_side(uv[:, 1]) - middle) * part])


LAMP_TOP = [(-0.527, 0.803), (-0.598, 0.802), (-0.682, 0.799), (-0.766, 0.791), (-0.867, 0.779)]  # (u, v): where the bonnet meets the lamp
BONNET_SIDE = [(0.248, 1.014), (0.181, 0.987), (0.114, 0.968), (0.056, 0.955), (-0.067, 0.938), (-0.189, 0.921), (-0.299, 0.904), (-0.410, 0.876), (-0.452, 0.858), (-0.494, 0.833), (-0.520, 0.806)]
BONNET_FRONT = [(-0.896, 0.789), (-0.944, 0.796), (-1.039, 0.798), (-1.137, 0.796), (-1.241, 0.794), (-1.362, 0.794), (-1.492, 0.794), (AHEAD, 0.794)]


def dense(points, step=0.02):
    points = np.asarray(points, float)
    return np.concatenate([a + (b - a) * np.linspace(0, 1, max(1, int(np.linalg.norm(b - a) / step)), endpoint=False)[:, None] for a, b in zip(points, points[1:])] + [points[-1:]])


BONNET_EDGE = skin(dense([*BONNET_SIDE, *LAMP_TOP, *BONNET_FRONT]))
BONNET_EDGE[-1, 0] = 0
_ridge = table([(-0.95, 0.794), (-0.87, 0.800), (-0.78, 0.840), (-0.70, 0.868), (-0.60, 0.892), (-0.48, 0.913), (-0.33, 0.936), (-0.14, 0.961), (0.0, 0.974), (0.14, 0.986), (0.30, 0.995)], 0.04)
_beside = table([(-0.90, 0.765), (-0.70, 0.795), (-0.49, 0.815), (-0.38, 0.853), (-0.25, 0.880), (0.0, 0.917), (0.18, 0.948), (0.30, 0.970)], 0.04)


def crease_at(y):
    """How far from the middle the bonnet's crease is: it runs from the windscreen towards the badge, and outside it the metal rises."""
    return 0.200 + 0.110 * np.clip((y + 0.93) / 1.13, 0, 1)


def _free(x, y):  # two broad ridges run back from the lamps, the middle lies a little lower
    beyond = np.clip(x - crease_at(y), 0, None)
    raised = 0.0170 * (1 - np.exp(-beyond / 0.085)) * np.exp(-beyond / 0.45)
    ridge = np.exp(-0.5 * ((x - 0.50 - 0.10 * np.clip((y + 0.7) / 0.9, 0, 1)) / 0.075) ** 2)
    return _ridge(y) + (_beside(y) - _ridge(y)) * np.clip(x / 0.80, 0, 1.2) ** 2.6 + (0.004 * ridge + raised) * np.clip((y + 0.88) / 0.35, 0, 1)


bonnet = tied(_free, BONNET_EDGE, over=0.21, power=2.6)
LID_SIDE = [(0.613, 3.393, 1.088), (0.655, 3.440, 1.050), (0.678, 3.480, 1.024), (0.697, 3.530, 1.009), (0.705, 3.586, 1.001), (0.703, 3.643, 0.994), (0.684, 3.690, 0.981), (0.651, 3.749, 0.938), (0.626, 3.768, 0.880), (0.592, 3.785, 0.815), (0.565, 3.797, 0.760), (0.540, 3.810, 0.700), (0.525, 3.820, 0.660)]
LID_MIDDLE = [(3.452, 1.101), (3.530, 1.095), (3.610, 1.088), (3.690, 1.080), (3.760, 1.072), (3.820, 1.065), (3.866, 1.060), (3.864, 1.000), (3.846, 0.930), (3.846, 0.860), (3.856, 0.780), (3.872, 0.710), (3.886, 0.655)]
lid = spanned(LID_MIDDLE, LID_SIDE, 2.3)
RIDGE = float(np.linalg.norm(np.diff(np.array(LID_MIDDLE), axis=0), axis=1)[:6].sum())  # the way to the edge where the lid turns down


def on_lid(points):
    """The lid's (x, way) for (u, v) of the skin, below its edge."""
    out, ways = [], np.linspace(RIDGE + 0.01, lid.long + 0.05, 120)
    for x, _, z in skin(np.asarray(points, float)):
        high = lid(np.column_stack([np.full(120, x), ways]))[:, 2]
        out.append((x, np.interp(-z, -high, ways)))
    return np.array(out)


def ahead(points):  # from (u, v) to what nose() takes
    return [(u - AHEAD, v) for u, v in points]


def whole(half):
    """Closes an outline over the middle: `half` begins and ends there, and goes along the car's left side."""
    half = ahead(half)
    return [(0.0, half[0][1]), *half[1:-1], (0.0, half[-1][1]), *[(-a, v) for a, v in half[-2:0:-1]]]
