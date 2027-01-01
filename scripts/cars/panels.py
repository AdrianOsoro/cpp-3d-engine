"""What a car is built of in Blender: pressed panels that all lie on one smooth skin, and strips, tubes, boxes and turned things.

A panel is an outline in two numbers (u, v), and a skin that says where (u, v) lies in space. Its surface directions come from the skin and not from its
triangles, so what it mirrors runs on over the gap into the next panel, as on a real car. Its edges are rolled, as pressed steel is.
In metres; x to the car's left, y to its back, z up."""
import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.geometry import delaunay_2d_cdt

MATERIALS = {}


def material(name, colour, metal=0.0, rough=0.5, coat=0.0, clear=0.0, glow=0.0):
    m = bpy.data.materials.new(name)
    if not m.node_tree:
        m.use_nodes = True
    shader = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*colour, 1)
    shader.inputs["Metallic"].default_value, shader.inputs["Roughness"].default_value = metal, rough
    shader.inputs["Coat Weight"].default_value, shader.inputs["Coat Roughness"].default_value = coat, 0.01
    shader.inputs["Transmission Weight"].default_value = clear
    if glow:
        shader.inputs["Emission Color"].default_value, shader.inputs["Emission Strength"].default_value = (*colour, 1), glow
    MATERIALS[name] = m


def keep(name, stuff, places, faces, normals=None, mirror=False, onto=None):
    """Adds a mesh. With `mirror` the same once more on the other side of the car. `onto`: for each corner its place in the material's picture, 0 to 1."""
    places = np.asarray(places, float)
    for side in ((1, -1) if mirror else (1,)):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([tuple(p) for p in places * (side, 1, 1)], [], [tuple(f if side > 0 else f[::-1]) for f in faces])
        mesh.materials.append(MATERIALS[stuff])
        if onto is not None:
            corners = np.empty(len(mesh.loops), int)
            mesh.loops.foreach_get("vertex_index", corners)
            mesh.uv_layers.new(name="picture").data.foreach_set("uv", np.asarray(onto, float)[corners].ravel())
        mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), bool))
        if normals is None:
            mesh.set_sharp_from_angle(angle=np.radians(32))
        else:
            mesh.normals_split_custom_set_from_vertices([tuple(n) for n in np.asarray(normals) * (side, 1, 1)])
        bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, mesh))


# Outlines -------------------------------------------------------------------------------------------------------------------------------------------------
def rounded(corners, radius, step=0.03):
    """A closed outline with round corners, a point at least every `step`. `radius`: one for all, or one each. It comes out anticlockwise."""
    corners = np.asarray(corners, float)
    many = len(corners)
    radii = np.broadcast_to(np.asarray(radius, float), many)
    if area(corners) < 0:
        corners, radii = corners[::-1], radii[::-1]
    out = []
    for i in range(many):
        at, before, after = corners[i], corners[i - 1], corners[(i + 1) % many]
        a, b = before - at, after - at
        la, lb = np.linalg.norm(a), np.linalg.norm(b)
        a, b = a / la, b / lb
        half = np.arccos(np.clip(a @ b, -1, 1)) / 2
        back = min(radii[i] / np.tan(half), 0.49 * la, 0.49 * lb)
        if back < 1e-5 or half > 1.55:
            out.append(at)
            continue
        r = back * np.tan(half)
        middle = at + (a + b) / np.linalg.norm(a + b) * r / np.sin(half)
        first, last = at + a * back - middle, at + b * back - middle
        turn = np.arctan2(first[0] * last[1] - first[1] * last[0], first @ last)
        for t in np.linspace(0, turn, max(3, int(abs(turn) / 0.2) + 1)):
            out.append(middle + (first[0] * np.cos(t) - first[1] * np.sin(t), first[0] * np.sin(t) + first[1] * np.cos(t)))
    dense = []
    for i, p in enumerate(out):
        q = out[(i + 1) % len(out)]
        pieces = max(1, int(np.ceil(np.linalg.norm(q - p) / step)))
        dense += [p + (q - p) * k / pieces for k in range(pieces)]
    return np.array(dense)


def smooth(points, times=3):
    """The same line with its corners cut again and again until it is a curve. Its ends stay."""
    points = np.asarray(points, float)
    for _ in range(times):
        a, b = points[:-1], points[1:]
        points = np.concatenate([points[:1], np.stack([0.75 * a + 0.25 * b, 0.25 * a + 0.75 * b], 1).reshape(-1, points.shape[1]), points[-1:]])
    return points


def both(half):
    """Half an outline and its other half: `half` begins and ends beside the middle."""
    return [*half, *[(-x, z) for x, z in half[::-1]]]


def circle(at, radius, points=48):
    t = np.linspace(0, 2 * np.pi, points, endpoint=False)
    return np.array(at) + radius * np.stack([np.cos(t), np.sin(t)], 1)


def area(line):
    x, y = np.asarray(line)[:, 0], np.asarray(line)[:, 1]
    return (x @ np.roll(y, -1) - y @ np.roll(x, -1)) / 2


def outwards(line):
    """At each point of an anticlockwise outline the way out of it, longer at corners so that a whole edge moves evenly."""
    before, after = line - np.roll(line, 1, 0), np.roll(line, -1, 0) - line
    a = np.stack([before[:, 1], -before[:, 0]], 1)
    b = np.stack([after[:, 1], -after[:, 0]], 1)
    a, b = a / np.linalg.norm(a, axis=1)[:, None], b / np.linalg.norm(b, axis=1)[:, None]
    both = a + b
    return both / np.maximum((both * a).sum(1), 0.5)[:, None]


def grown(line, by):
    """The outline moved outwards by so much, or inwards. Where a round corner is too tight for that, it becomes a sharp one."""
    line = line if area(line) > 0 else line[::-1]
    line = line[np.linalg.norm(line - np.roll(line, 1, 0), axis=1) > 1e-9]
    out = line + outwards(line) * by
    a, b = line[None], np.roll(line, -1, 0)[None]

    def far_enough(points):
        along = np.clip(((points[:, None] - a) * (b - a)).sum(2) / ((b - a) ** 2).sum(2), 0, 1)
        return np.linalg.norm(points[:, None] - a - along[..., None] * (b - a), axis=2).min(1) > abs(by) * 0.98 - 1e-6

    good = far_enough(out)
    if good.all() or good.sum() < 3:
        return out[good]
    many, sharp, corner = len(line), [], []
    for i in np.nonzero(good)[0]:
        sharp.append(out[i])
        corner.append(False)
        if good[(i + 1) % many]:
            continue
        j = next(k % many for k in range(i + 1, i + many) if good[k % many])
        here, there, across = line[i] - line[i - 1], line[j] - line[(j + 1) % many], out[j] - out[i]  # both run on to the corner
        turn = here[0] * there[1] - here[1] * there[0]
        if abs(turn) > 0.05 * np.linalg.norm(here) * np.linalg.norm(there):
            on, back = (across[0] * there[1] - across[1] * there[0]) / turn, (across[0] * here[1] - across[1] * here[0]) / turn
            at = out[i] + on * here
            if on > 0 and back > 0 and far_enough(at[None])[0] and np.linalg.norm(line - at, axis=1).min() < 3 * abs(by):  # no long thorns
                sharp.append(at)
                corner.append(True)
    sharp, corner = np.array(sharp), np.array(corner)
    if corner.any():  # points close beside a new corner lie on its edges anyway, and would be in the way when those are rolled
        beside = np.linalg.norm(sharp[:, None] - sharp[corner][None], axis=2).min(1) < 0.006
        sharp = sharp[corner | ~beside]
    return sharp


def without_loops(line, longest=0.04):
    """An outline moved inwards makes a small loop in every corner tighter than the way it moved. All points of such a loop go to where it crosses itself."""
    line = line.copy()
    many = len(line)
    ends = np.roll(line, -1, 0)
    for ahead in range(2, min(24, many // 3)):
        a, b, c, d = line, ends, np.roll(line, -ahead, 0), np.roll(ends, -ahead, 0)
        r, s, q = b - a, d - c, c - a
        cross = r[:, 0] * s[:, 1] - r[:, 1] * s[:, 0]
        cross = np.where(np.abs(cross) < 1e-14, np.inf, cross)
        t, u = (q[:, 0] * s[:, 1] - q[:, 1] * s[:, 0]) / cross, (q[:, 0] * r[:, 1] - q[:, 1] * r[:, 0]) / cross
        for i in np.nonzero((t > 0) & (t < 1) & (u > 0) & (u < 1))[0]:
            loop = (i + 1 + np.arange(ahead)) % many
            at = a[i] + r[i] * t[i]
            if np.linalg.norm(line[loop] - at, axis=1).max() < longest:
                line[loop] = at
        ends = np.roll(line, -1, 0)
    return line


def inside(points, line):
    x, y = points[:, 0][:, None], points[:, 1][:, None]
    a, b = line, np.roll(line, -1, 0)
    crosses = (a[:, 1] > y) != (b[:, 1] > y)
    with np.errstate(divide="ignore", invalid="ignore"):
        at = a[:, 0] + (y - a[:, 1]) / (b[:, 1] - a[:, 1]) * (b[:, 0] - a[:, 0])
    return (crosses & (x < at)).sum(1) % 2 == 1


# Panels ---------------------------------------------------------------------------------------------------------------------------------------------------
def looks(skin, uv, facing):
    e = 1e-3
    du = skin(uv + (e, 0)) - skin(uv - (e, 0))
    dv = skin(uv + (0, e)) - skin(uv - (0, e))
    n = np.cross(du, dv)
    n /= np.linalg.norm(n, axis=1)[:, None]
    way = facing(skin(uv)) if callable(facing) else np.asarray(facing, float)
    return n * np.where((n * way).sum(1) < 0, -1, 1)[:, None], du / (2 * e), dv / (2 * e)


def panel(name, stuff, skin, outline, facing, holes=(), roll=0.003, deep=0.014, sunk=0.0, cell=0.04, creases=(), folds=(), mirror=False, onto=None):
    """`onto`: from places on the skin to places in the picture of its material. `creases`: at these v the skin bends sharply, so there it gets more points. `folds`: lines, each from one place to another, along which it bends sharply. `facing`: roughly where it looks, one direction or a function of places on it. `roll`: radius of its edges, `deep`: how far they are folded back, `sunk`: how far all of it lies below the skin."""
    places, normals, faces, flat, loops, spots = [], [], [], [], [], []

    def add(line, out, angle, drop):  # one ring round an edge; `angle` from flat on to straight outwards
        n, du, dv = looks(skin, line, facing)
        way = du * out[:, :1] + dv * out[:, 1:]
        way /= np.maximum(np.linalg.norm(way, axis=1), 1e-9)[:, None]
        first = sum(len(p) for p in places)
        places.append(skin(line) - n * (drop + sunk))
        spots.append(line)
        looking = n * np.cos(angle) + way * np.sin(angle)
        normals.append(looking / np.linalg.norm(looking, axis=1)[:, None])
        return np.arange(first, first + len(line))

    def strip(a, b):
        for i in range(len(a)):
            k = (i + 1) % len(a)
            faces.append((a[i], a[k], b[k], b[i]))

    for k, line in enumerate([outline, *holes]):
        line = line if area(line) > 0 else line[::-1]
        way = outwards(line) * (1 if k == 0 else -1)
        inner = without_loops(line - way * roll)
        rings = [add(line + (inner - line) * (1 - np.sin(a)), way, a, roll * (1 - np.cos(a))) for a in (0, np.pi / 6, np.pi / 3, np.pi / 2)]
        rings.append(add(line, way, np.pi / 2, max(deep, roll)))
        for a, b in zip(rings, rings[1:]):
            strip(a, b)
        flat.append(inner)
        loops.append(rings[0])
    low, high = flat[0].min(0), flat[0].max(0)
    rows = np.arange(low[1], high[1], cell)
    if len(creases):
        near = np.concatenate([np.asarray(creases)[:, None] + np.arange(-3, 4) * 0.0035]).ravel()
        rows = np.concatenate([rows[np.abs(rows[:, None] - near).min(1) > 0.004], np.unique(np.round(near, 4))])
    grid = np.stack(np.meshgrid(np.arange(low[0], high[0], cell), rows), -1).reshape(-1, 2)
    bent = np.zeros((0, 2))
    for start, end in folds:  # a row of points close on either side, so that no triangle lies across it
        start, end = np.asarray(start), np.asarray(end)
        long = np.linalg.norm(end - start)
        way = (end - start) / long
        aside = np.array([-way[1], way[0]])
        from_it, along = (grid - start) @ aside, (grid - start) @ way
        grid = grid[(np.abs(from_it) > 0.0035) | (along < 0) | (along > long)]
        steps = start + np.linspace(0, 1, int(long / cell) + 2)[:, None] * (end - start)
        bent = np.concatenate([bent, steps + aside * 0.0012, steps - aside * 0.0012])
    if len(bent):  # where two folds meet both leave a point: a triangle between those has no size, looks anywhere, and flashes in the paint
        twice = np.triu(np.linalg.norm(bent[:, None] - bent, axis=2) < 0.001, 1).any(0)
        bent = bent[~twice]

    def well_within(points, from_edge):
        good = inside(points, grown(flat[0], -from_edge))
        for hole in flat[1:]:
            good &= ~inside(points, grown(hole, from_edge))
        return points[good]

    grid = well_within(grid, 0.012)
    if len(bent):
        grid = np.concatenate([grid, well_within(bent, 0.0015)])
    if len(grid):
        n, _, _ = looks(skin, grid, facing)
        first = sum(len(p) for p in places)
        places.append(skin(grid) - n * sunk)
        spots.append(grid)
        normals.append(n)
        loops.append(np.arange(first, first + len(grid)))
        flat.append(grid)
    points, number = np.concatenate(flat), np.concatenate(loops)
    edges, start = [], 0
    for line in flat[:1 + len(holes)]:
        edges += [(start + i, start + (i + 1) % len(line)) for i in range(len(line))]
        start += len(line)
    made, _, triangles, whose, _, _ = delaunay_2d_cdt([Vector(p) for p in points], edges, [], 0, 1e-7)
    made = np.array([tuple(p) for p in made])
    crossed = [tuple(np.round(made[i], 3)) for i, w in enumerate(whose) if not w]
    if crossed:
        raise ValueError(f"the outline of '{name}' crosses itself or a hole at {crossed[:4]}")
    middles = np.array([made[list(t)].mean(0) for t in triangles])
    good = inside(middles, flat[0])
    for hole in flat[1:1 + len(holes)]:
        good &= ~inside(middles, hole)
    faces += [tuple(number[whose[i][0]] for i in t) for t, g in zip(triangles, good) if g]
    places, normals = np.concatenate(places), np.concatenate(normals)
    out = []
    for f in faces:  # each face looks where its corners look
        a, b, c = places[f[0]], places[f[1]], places[f[2]]
        n = np.cross(b - a, c - a)
        if len(f) == 4:
            n = n + np.cross(c - a, places[f[3]] - a)
        out.append(f if n @ normals[list(f)].sum(0) >= 0 else f[::-1])
    keep(name, stuff, places, out, normals, mirror, None if onto is None else onto(np.concatenate(spots)))


# Everything else --------------------------------------------------------------------------------------------------------------------------------------------
def sweep(name, stuff, path, profile, up=(0, 0, 1), closed=False, mirror=False, solid=True, slanted=False):
    """`profile` (aside, up) goes along `path`. `up` as seen from the path: one direction, or one for each point. `slanted`: it need not be square to the path."""
    path, profile = np.asarray(path, float), np.asarray(profile, float)
    way = np.roll(path, -1, 0) - np.roll(path, 1, 0) if closed else np.gradient(path, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    up = np.broadcast_to(np.asarray(up, float), path.shape)
    aside = np.cross(way, up)
    aside /= np.linalg.norm(aside, axis=1)[:, None]
    if not slanted:
        up = np.cross(aside, way)
    many, ring = len(path), len(profile)
    places = (path[:, None] + aside[:, None] * profile[None, :, :1] + up[:, None] * profile[None, :, 1:]).reshape(-1, 3)
    faces = []
    for i in range(many if closed else many - 1):
        k = (i + 1) % many
        faces += [(i * ring + j, i * ring + (j + 1) % ring, k * ring + (j + 1) % ring, k * ring + j) for j in range(ring if solid else ring - 1)]
    if not closed and solid:
        faces += [tuple(range(ring))[::-1], tuple((many - 1) * ring + j for j in range(ring))]
    if solid:
        faces = outside(places, faces)
    keep(name, stuff, places, faces, None, mirror)


def outside(places, faces):
    """Turns all faces of a closed thing round if it is inside out."""
    p = np.asarray(places)
    size = sum(np.dot(p[f[0]], np.cross(p[f[i]], p[f[i + 1]])) for f in faces for i in range(1, len(f) - 1))
    return faces if size > 0 else [f[::-1] for f in faces]


def ring(radius, points=14, flat=1.0):
    return circle((0, 0), radius, points) * (1, flat)


def box(name, stuff, low, high, round_by=0.01, mirror=False, turn=None, segments=3):
    """`turn`: (degrees, axis), about its middle."""
    low, high = np.asarray(low, float), np.asarray(high, float)
    soup = bmesh.new()
    bmesh.ops.create_cube(soup, size=1)
    bmesh.ops.scale(soup, vec=Vector(high - low), verts=soup.verts)
    if round_by:
        bmesh.ops.bevel(soup, geom=soup.edges[:], offset=min(round_by, 0.49 * (high - low).min()), segments=segments, profile=0.5, affect="EDGES")
    if turn:
        bmesh.ops.rotate(soup, matrix=Matrix.Rotation(np.radians(turn[0]), 3, turn[1]), verts=soup.verts)
    bmesh.ops.translate(soup, vec=Vector((low + high) / 2), verts=soup.verts)
    soup.verts.index_update()
    keep(name, stuff, [tuple(v.co) for v in soup.verts], [tuple(v.index for v in f.verts) for f in soup.faces], None, mirror)
    soup.free()


def block(name, stuff, corners, round_by=0.004, mirror=False):
    """The body with flat faces that just holds all `corners`, its edges a little round. Faces that lean less than ten degrees apart count as one."""
    soup = bmesh.new()
    for corner in corners:
        soup.verts.new(corner)
    made = bmesh.ops.convex_hull(soup, input=soup.verts)
    bmesh.ops.delete(soup, geom=list({e for e in made["geom_interior"] + made["geom_unused"] if isinstance(e, bmesh.types.BMVert)}), context="VERTS")
    bmesh.ops.dissolve_limit(soup, angle_limit=np.radians(10), verts=soup.verts, edges=soup.edges)
    bmesh.ops.recalc_face_normals(soup, faces=soup.faces)
    bmesh.ops.bevel(soup, geom=soup.edges[:], offset=round_by, segments=3, profile=0.5, affect="EDGES", clamp_overlap=True)
    soup.verts.index_update()
    keep(name, stuff, [tuple(v.co) for v in soup.verts], [tuple(v.index for v in f.verts) for f in soup.faces], None, mirror)
    soup.free()


def wedge(name, stuff, front, back, round_by=0.003, mirror=False):
    """A block between two four-cornered ends, each given as its corners in order round it."""
    soup = bmesh.new()
    a, b = [[soup.verts.new(p) for p in end] for end in (front, back)]
    for side in (a, b[::-1], *[(a[i], b[i], b[(i + 1) % 4], a[(i + 1) % 4]) for i in range(4)]):
        soup.faces.new(side)
    bmesh.ops.recalc_face_normals(soup, faces=soup.faces)
    bmesh.ops.bevel(soup, geom=soup.edges[:], offset=round_by, segments=3, profile=0.5, affect="EDGES")
    soup.verts.index_update()
    keep(name, stuff, [tuple(v.co) for v in soup.verts], [tuple(v.index for v in f.verts) for f in soup.faces], None, mirror)
    soup.free()


def turned(name, stuff, at, axis, profile, points=64, mirror=False, wavy=None):
    """A thing from the lathe: `profile` (along the axis, radius). `wavy(angle, along, radius)` gives the radius back changed."""
    axis = np.asarray(axis, float) / np.linalg.norm(axis)
    one = np.cross(axis, (0, 0, 1) if abs(axis[2]) < 0.9 else (0, 1, 0))
    one /= np.linalg.norm(one)
    two = np.cross(axis, one)
    t = np.linspace(0, 2 * np.pi, points, endpoint=False)
    places, many = [], len(profile)
    for along, radius in profile:
        r = np.full(points, float(radius)) if wavy is None else wavy(t, along, radius)
        places.append(np.asarray(at) + axis * along + (np.cos(t) * r)[:, None] * one + (np.sin(t) * r)[:, None] * two)
    faces = []
    for i in range(many - 1):
        faces += [(i * points + j, i * points + (j + 1) % points, (i + 1) * points + (j + 1) % points, (i + 1) * points + j) for j in range(points)]
    keep(name, stuff, np.concatenate(places), faces, None, mirror)


def loft(name, stuff, a, b, bulge, facing, mirror=True, across=9, calm=0):
    """A smooth strip from one line to another, arched outwards by `bulge`, one for all or one for each point. `facing`: roughly where outwards is, likewise.
    `calm`: over how many points to each side the way outwards is evened out, where one of the lines has a sharp corner."""
    a, b, facing = np.asarray(a), np.asarray(b), np.asarray(facing, float)
    t = np.linspace(0, 1, across)[None, :, None]
    along = np.gradient((a + b) / 2, axis=0)
    out = np.cross(along, b - a)
    out *= (np.where((out * facing).sum(1) < 0, -1, 1) / np.linalg.norm(out, axis=1))[:, None]
    if calm:
        near = np.maximum(calm + 1 - np.abs(np.subtract.outer(np.arange(len(a)), np.arange(len(a)))), 0)
        out = near @ out
        out /= np.linalg.norm(out, axis=1)[:, None]
    places = a[:, None] * (1 - t) + b[:, None] * t + out[:, None] * np.broadcast_to(bulge, len(a))[:, None, None] * np.sin(np.pi * t)
    along, over = np.gradient(places, axis=0), np.gradient(places, axis=1)
    normals = np.cross(along, over)
    normals *= (np.where((normals * out[:, None]).sum(2) < 0, -1, 1) / np.linalg.norm(normals, axis=2))[..., None]
    n, faces = len(a), []
    for i in range(n - 1):
        for k in range(across - 1):
            f = (i * across + k, i * across + k + 1, (i + 1) * across + k + 1, (i + 1) * across + k)
            p = places.reshape(-1, 3)
            turned_right = np.cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]) @ out[i] > 0
            faces.append(f if turned_right else f[::-1])
    keep(name, stuff, places.reshape(-1, 3), faces, normals.reshape(-1, 3), mirror)


def keep_ring(name, stuff, rings, part, facing=-1):
    """Outlines one behind the other, such as those of a mirror's cap, joined where `part` says so; on both sides of the car."""
    many, places = len(rings[0]), np.concatenate(rings)
    faces = []
    for i in range(len(rings) - 1):
        for k in range(many):
            if part[k] and part[(k + 1) % many]:
                f = (i * many + k, i * many + (k + 1) % many, (i + 1) * many + (k + 1) % many, (i + 1) * many + k)
                faces.append(f if facing < 0 else f[::-1])
    middle = places.mean(0)
    p = places
    good = []
    for f in faces:
        n = np.cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]) + np.cross(p[f[2]] - p[f[0]], p[f[3]] - p[f[0]])
        away = p[list(f)].mean(0) - (middle + (0, 0.05, 0))
        good.append(f if (n @ away) * -facing > 0 else f[::-1])
    keep(name, stuff, places, good, None, True)
