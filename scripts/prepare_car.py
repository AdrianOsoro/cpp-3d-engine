# Makes something to drive of a model of a car: the right size, its nose to the front, its wheels apart from the body, and lighter copies for afar.
#
#   blender -b --factory-startup -P scripts/prepare_car.py -- CAR.glb FOLDER LENGTH_IN_METRES [front=-y|+y|-x|+x] [mass=KILOS] [near=300000] [middle=80000] [far=35000]
#
# In FOLDER are then body.glb, wheel_0.glb to wheel_3.glb (front left, front right, rear left, rear right; the hub in the middle), the same with _middle for
# a few car lengths away and with _far for afar, and car.txt: what rigid::CarPlan wants to know. The model may come from a stranger: this only reads it, and runs nothing that is in it.
# What it has to put right it says with MENDED, and what is wrong with the car when it is done with FAULT (car_faults.py): then there is no car.txt.
import bmesh
import bpy
import numpy as np
import os
import sys
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import car_faults  # noqa: E402

words = sys.argv[sys.argv.index("--") + 1:]
SOURCE, FOLDER, LENGTH = words[0], words[1], float(words[2])
MORE = dict(word.split("=") for word in words[3:])
NEAR, MIDDLE, FAR = (int(MORE.get(name, most)) for name, most in (("near", 300000), ("middle", 80000), ("far", 35000)))
TINY = 0.045  # metres: two pixels of a picture 1920 wide, 30 m away
SAME = 2e-5  # metres: corners so near are one
WHITE = 0.8  # of the light: whiter is no paint
RUBBER = ("tire", "tyre", "rubber", "pneu")


def meshes():
    return [o for o in bpy.context.scene.objects if o.type == "MESH" and len(o.data.polygons)]


def corners_of(thing):
    flat = np.empty(3 * len(thing.data.vertices), np.float32)
    thing.data.vertices.foreach_get("co", flat)
    return flat.reshape(-1, 3)


def pieces(thing):
    """Which piece each face belongs to: faces that share a corner, or have one at the same place, hang together."""
    thing.data.calc_loop_triangles()
    places = corners_of(thing)
    _, same = np.unique(np.round(places / SAME).astype(np.int64), axis=0, return_inverse=True)
    many = len(thing.data.polygons)
    starts, totals = np.empty(many, np.int32), np.empty(many, np.int32)
    thing.data.polygons.foreach_get("loop_start", starts)
    thing.data.polygons.foreach_get("loop_total", totals)
    of_loop = np.empty(len(thing.data.loops), np.int32)
    thing.data.loops.foreach_get("vertex_index", of_loop)
    of_loop = same.reshape(-1)[of_loop]
    face = np.repeat(np.arange(many), totals)
    label = np.arange(same.max() + 1)
    while True:  # each face takes the smallest number of its corners, each corner the smallest of its faces
        of_face = np.minimum.reduceat(label[of_loop], starts)
        after = label.copy()
        np.minimum.at(after, of_loop, of_face[face])
        after = after[after]
        if np.array_equal(after, label):
            return of_face, places, starts, totals
        label = after


def straighten():
    """All meshes on their own, without parents, in metres, lying on z = 0 with the nose to -y, as glTF's front comes into Blender."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SOURCE)
    for thing in meshes():
        where = thing.matrix_world.copy()
        thing.data = thing.data.copy()
        thing.modifiers.clear()
        thing.parent = None
        thing.data.transform(where)
        if where.determinant() < 0:
            thing.data.flip_normals()
        thing.matrix_world = Matrix()
    for other in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(other)
    front = MORE.get("front", "-y")
    turn = Matrix.Rotation({"-y": 0, "+y": np.pi, "-x": np.pi / 2, "+x": -np.pi / 2}[front], 4, "Z")
    for thing in meshes():
        thing.data.transform(turn)


def scale_by():
    all_places = np.concatenate([corners_of(o) for o in meshes()])
    low, high = np.percentile(all_places, 0.02, axis=0), np.percentile(all_places, 99.98, axis=0)  # a stray corner far off does not count
    size = LENGTH / (high[1] - low[1])
    if not 0.9 < size < 1.1:
        print(f"MENDED: in its file it is {high[1] - low[1]:.4g} m long, and {LENGTH} m is right")
    if abs(low[2] * size) > 0.05:
        print(f"MENDED: in its file the lowest of it is {low[2] * size:.2f} m above the road")
    put = Matrix.Diagonal((size, size, size, 1)) @ Matrix.Translation(Vector((-(low[0] + high[0]) / 2, -(low[1] + high[1]) / 2, -low[2])))
    for thing in meshes():
        thing.data.transform(put)


class Piece:
    def __init__(self, thing, number, low, high):
        self.thing, self.number, self.low, self.high = thing, number, low, high
        self.middle, self.size = (low + high) / 2, high - low


def list_pieces():
    out, labels = [], {}
    for thing in meshes():
        of_face, places, starts, totals = pieces(thing)
        names, number = np.unique(of_face, return_inverse=True)
        labels[thing.name] = number
        of_loop = np.empty(len(thing.data.loops), np.int32)
        thing.data.loops.foreach_get("vertex_index", of_loop)
        at, of = places[of_loop], np.repeat(number, totals)
        low, high = np.full((len(names), 3), np.inf), np.full((len(names), 3), -np.inf)
        np.minimum.at(low, of, at)
        np.maximum.at(high, of, at)
        out += [Piece(thing, i, low[i], high[i]) for i in range(len(names))]
    return out, labels


def find_tyres(all_pieces):
    """At each corner the largest round, upright thing, together with all rings about the same axle that are nearly as large: tyres are often made of slices."""
    def round_enough(p):
        return 0.4 < p.size[2] < 1.6 and 0.8 < p.size[1] / p.size[2] < 1.1 and p.size[0] < 0.62 * p.size[2]
    tyres = []
    for along in (-1, 1):
        for side in (1, -1):  # with the nose to -y the left side is +x
            here = [p for p in all_pieces if round_enough(p) and p.middle[0] * side > 0.4 and p.middle[1] * along > 0.6 and p.middle[2] < 0.75 * p.size[2] + 0.1]
            if not here:
                sys.exit(f"NO WHEEL at the {'front' if along < 0 else 'rear'} {'left' if side > 0 else 'right'}")
            tyre = max(here, key=lambda p: (round(p.size[2], 2), p.size[0]))
            rings = [p for p in here if np.hypot(*(p.middle - tyre.middle)[1:]) < 0.03 and p.size[2] > 0.85 * tyre.size[2]]
            low, high = np.min([p.low for p in rings], axis=0), np.max([p.high for p in rings], axis=0)
            whole = Piece(tyre.thing, tyre.number, low, high)
            tyres.append(whole)
    return tyres


def axle_of(thing, chosen):
    """The way in which a tyre is thinnest: its axle, however it is steered."""
    faces = np.nonzero(chosen)[0]
    middles = np.empty(3 * len(thing.data.polygons), np.float32)
    thing.data.polygons.foreach_get("center", middles)
    middles = middles.reshape(-1, 3)[faces]
    middles = middles - (middles.min(axis=0) + middles.max(axis=0)) / 2
    angles = np.linspace(-0.8, 0.8, 641)
    wide = [np.ptp(middles[:, 0] * np.cos(a) + middles[:, 1] * np.sin(a)) for a in angles]
    return float(angles[int(np.argmin(wide))])


def split(all_pieces, labels, tyres):
    """A material name for each face says to which wheel it goes. Returns the lists of objects: the body's, and those of each wheel."""
    hubs = [t.middle.copy() for t in tyres]
    radii = [t.size[2] / 2 for t in tyres]
    turns = [axle_of(t.thing, labels[t.thing.name] == t.number) for t in tyres]
    ground = float(np.mean([t.low[2] for t in tyres]))
    goes = {name: np.full(number.max() + 1, -1) for name, number in labels.items()}
    for p in all_pieces:
        if p.high[2] < ground + 0.01 or p.low[2] < ground - 0.05:
            goes[p.thing.name][p.number] = 9  # it lies on the road: a shadow that someone has painted, or a stand
            continue
        for k, (hub, radius, tyre) in enumerate(zip(hubs, radii, tyres)):
            far = np.maximum(np.abs(p.low - hub), np.abs(p.high - hub))
            if max(far[1], far[2]) < radius * 1.02 and far[0] < tyre.size[0] / 2 + 0.06:
                goes[p.thing.name][p.number] = k
    out = {k: [] for k in (-1, 0, 1, 2, 3, 9)}
    for thing in meshes():
        of_face = goes[thing.name][labels[thing.name]]
        for k in np.unique(of_face):
            copy = thing
            if (of_face != k).any():
                copy = thing.copy()
                copy.data = thing.data.copy()
                bpy.context.scene.collection.objects.link(copy)
                away = of_face != k
                soup = bmesh.new()
                soup.from_mesh(copy.data)
                soup.faces.ensure_lookup_table()
                bmesh.ops.delete(soup, geom=[soup.faces[i] for i in np.nonzero(away)[0]], context="FACES")
                soup.to_mesh(copy.data)
                soup.free()
            out[int(k)].append(copy)
        if len(np.unique(of_face)) > 1:
            thing.data.clear_geometry()
    return out, hubs, radii, turns, ground


def triangles(things):
    return sum(len(p.vertices) - 2 for o in things for p in o.data.polygons)


def gather(things):
    """Some files keep a few hundred triangles of a surface apart from the rest of it. They would stay as they are while all around them becomes simpler, and
    the paint would have holes: so what has the same material and no corner that the larger one has not goes into that."""
    left, strays = sorted(things, key=lambda o: -triangles([o])), 0
    places = {o: set(map(tuple, np.unique(np.round(corners_of(o) / SAME).astype(np.int64), axis=0).tolist())) for o in things}
    out = []
    while left:
        whole = left.pop(0)
        its = [o for o in left if list(o.data.materials) == list(whole.data.materials) and places[o] <= places[whole]]
        if its:
            strays += triangles(its)
            left = [o for o in left if o not in its]
            with bpy.context.temp_override(active_object=whole, object=whole, selected_objects=[whole, *its], selected_editable_objects=[whole, *its]):
                bpy.ops.object.join()
        out.append(whole)
    if strays:
        print("JOINED:", strays, "stray triangles with the surface around them")
    return out


def keep_in_bounds(simpler):
    """Made very simple, a part now and then throws a corner far out of itself, and a long shadow with it. Then it stays finer. `simpler`: modifiers by part."""
    bounds = {thing: (corners_of(thing).min(axis=0) - 0.02, corners_of(thing).max(axis=0) + 0.02) for thing in simpler}
    left = dict(simpler)
    while left:
        now = bpy.context.evaluated_depsgraph_get()  # of all at once, for each time costs as much as for one
        for thing, modifier in list(left.items()):
            places, (low, high) = corners_of(thing.evaluated_get(now)), bounds[thing]
            if len(places) and (places >= low).all() and (places <= high).all() or modifier.ratio >= 1:
                del left[thing]
        for modifier in left.values():
            modifier.ratio = min(1, 2 * modifier.ratio)


def is_pane(thing):
    """Glass: two faces a few millimetres apart, and each scratch in the way they look shows as a streak of sun."""
    for m in thing.data.materials:
        shader = next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if m and m.node_tree else None
        if shader and (shader.inputs["Alpha"].default_value < 1 or shader.inputs["Transmission Weight"].default_value > 0):
            return True
    return False


def mirrors(thing):
    """Bright bare metal: it too shows each corner that looks a little aside."""
    for m in thing.data.materials:
        shader = next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if m and m.node_tree else None
        if shader and shader.inputs["Metallic"].default_value > 0.9 and shader.inputs["Roughness"].default_value < 0.3 and min(shader.inputs["Base Color"].default_value[:3]) > 0.3:
            return True
    return False


def write(name, things, most, keeps=0.12, smallest=0, shining=0.0):
    """One file. Whatever has more than its share of `most` triangles becomes simpler; small parts stay as they are, but for those that are not `smallest`
    metres long, which are left out. Each keeps this part of what it has above its share, so with many parts there may be more than `most`: that is said. Glass stays as it is, and so does
    bright metal, the smallest parts first, up to the part `shining` of `most`."""
    things = [o for o in things if max(o.dimensions) >= smallest]
    many, fulls = triangles(things), []
    if many > most:
        stays, bright = {o for o in things if is_pane(o)}, 0
        for thing in sorted((o for o in things if o not in stays and mirrors(o)), key=lambda o: triangles([o])):
            bright += triangles([thing])
            if bright > shining * most:
                break
            stays.add(thing)
        solid = [o for o in things if o not in stays]
        counts = {o.name: triangles([o]) for o in solid}
        left = max(most - triangles(stays), 0)
        low, high = 0, max(counts.values())
        for _ in range(40):  # up to how many triangles may one part have, so that all together fit
            level = (low + high) / 2
            low, high = (level, high) if sum(min(c, level + keeps * max(c - level, 0)) for c in counts.values()) < left else (low, level)
        simpler = {}
        for thing in solid:
            wanted = min(counts[thing.name], low + keeps * max(counts[thing.name] - low, 0))
            if wanted < 0.97 * counts[thing.name] and counts[thing.name] > 60:
                # Where two triangles have a corner each at the same place they would part, and the paint would have holes.
                thing.modifiers.new("joined", "WELD").merge_threshold = SAME
                simpler[thing] = thing.modifiers.new("simpler", "DECIMATE")
                simpler[thing].ratio = wanted / counts[thing.name]
        keep_in_bounds(simpler)
        for thing in simpler:
            # Paint mirrors, and shows every surface that looks a little aside: so each corner looks where the full model does at that place.
            full = bpy.data.objects.new("full", thing.data)
            bpy.context.scene.collection.objects.link(full)
            full.hide_set(True)
            fulls.append(full)
            looks = thing.modifiers.new("looks", "DATA_TRANSFER")
            looks.object, looks.use_loop_data, looks.data_types_loops, looks.loop_mapping = full, True, {"CUSTOM_NORMAL"}, "POLYINTERP_NEAREST"
    bpy.ops.object.select_all(action="DESELECT")
    for thing in things:
        thing.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(FOLDER, name + ".glb"), export_format="GLB", use_selection=True, export_apply=True, export_animations=False, export_yup=True)
    now = bpy.context.evaluated_depsgraph_get()
    print(name, "has", sum(len(p.vertices) - 2 for o in things for p in o.evaluated_get(now).data.polygons), "triangles of", many, "and should have", most)
    for thing in things:
        thing.modifiers.clear()
    for full in fulls:
        bpy.data.objects.remove(full)
    return many


def shrink_pictures(most):
    for image in bpy.data.images:
        wide, high = image.size
        if max(wide, high) > most:
            image.scale(max(1, wide * most // max(wide, high)), max(1, high * most // max(wide, high)))


def shader_of(material):
    return next((n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if material and material.node_tree else None


def metal_of(shader):
    """How much of it is metal: the number, or the mean of the picture that says it, which is blue in glTF, times the numbers on its way."""
    socket, share = shader.inputs["Metallic"], 1.0
    if not socket.links:
        return socket.default_value
    while socket.links:
        node = socket.links[0].from_node
        if node.type == "TEX_IMAGE":
            return share * float(np.array(node.image.pixels[:], np.float32)[2::4].mean()) if node.image and node.image.size[0] else share
        if node.type == "MATH" and node.operation == "MULTIPLY":
            share *= np.prod([i.default_value for i in node.inputs[:2] if not i.links])
        socket = next((i for i in node.inputs if i.links), None)
        if socket is None:
            break
    return share


def colour_of(shader):
    return None if shader.inputs["Base Color"].links else tuple(shader.inputs["Base Color"].default_value[:3])


def says(shader, name, value):
    for link in list(shader.inputs[name].links):
        shader.id_data.links.remove(link)
    shader.inputs[name].default_value = value


def outside(things):
    """Name, share, colour and metal of each material that is seen from both sides, from ahead, from behind and from above."""
    own, met = set(things), {}
    places = np.concatenate([corners_of(o) for o in things])
    low, high = places.min(axis=0), places.max(axis=0)
    now = bpy.context.evaluated_depsgraph_get()
    for axis, ends in ((0, (-1, 1)), (1, (-1, 1)), (2, (1,))):
        a, b = [i for i in range(3) if i != axis]
        for end in ends:
            way = Vector([-end if i == axis else 0 for i in range(3)])
            for u in np.linspace(low[a], high[a], 80):
                for v in np.linspace(low[b], high[b], 80):
                    start = Vector((0, 0, 0))
                    start[axis], start[a], start[b] = (high[axis] + 1 if end > 0 else low[axis] - 1), u, v
                    hit, _, _, face, thing, _ = bpy.context.scene.ray_cast(now, start, way)
                    if hit and thing.original in own and len(thing.original.data.materials):
                        material = thing.original.data.materials[thing.original.data.polygons[face].material_index]
                        met[material] = met.get(material, 0) + 1
    shaders = {m: shader_of(m) for m in met}
    return [(m.name, many / sum(met.values()), colour_of(shaders[m]), metal_of(shaders[m])) for m, many in sorted(met.items(), key=lambda one: -one[1]) if shaders[m]]


def tidy_materials():
    for m in bpy.data.materials:
        low = m.name.lower()
        shader = shader_of(m)
        if shader is None:
            continue
        if any(word in low for word in RUBBER) and "side" not in low:  # some say that rubber is metal
            says(shader, "Metallic", 0)
            says(shader, "Roughness", 0.85)
        if "paint" in low or low in ("body",):
            if car_faults.bare_metal(colour_of(shader), metal_of(shader)):
                print(f"MENDED: '{m.name}' is {metal_of(shader):.0%} metal without a colour, like chrome or steel: now it is paint of that grey")
                says(shader, "Metallic", 0)
                shader.inputs["Base Color"].default_value = (*(min(c, WHITE) for c in colour_of(shader)), 1)
            if shader.inputs["Coat Weight"].default_value == 0 and not shader.inputs["Coat Weight"].links:
                shader.inputs["Coat Weight"].default_value, shader.inputs["Coat Roughness"].default_value = 1, 0.04


os.makedirs(FOLDER, exist_ok=True)
straighten()
scale_by()
found, numbers = list_pieces()
tyres = find_tyres(found)
parts, hubs, radii, turns, ground = split(found, numbers, tyres)
parts = {k: gather(things) for k, things in parts.items()}
tidy_materials()
shrink_pictures(2048)
# Its own middle is that between the axles, on the road.
axles = [(hubs[0] + hubs[1]) / 2, (hubs[2] + hubs[3]) / 2]
middle = Vector(((axles[0][0] + axles[1][0]) / 2, (axles[0][1] + axles[1][1]) / 2, ground))
for thing in parts[-1]:
    thing.data.transform(Matrix.Translation(-middle))
places = np.concatenate([corners_of(o) for o in parts[-1]])
low, high = np.percentile(places, 0.02, axis=0), np.percentile(places, 99.98, axis=0)
for k in range(4):
    for thing in parts[k]:
        thing.data.transform(Matrix.Rotation(-turns[k], 4, "Z") @ Matrix.Translation(-Vector(hubs[k])))
lines = [f"box {-high[0]:.3f} {low[2]:.3f} {low[1]:.3f} {-low[0]:.3f} {high[2]:.3f} {high[1]:.3f}"]  # in the engine's own directions: x right, y up, z back
for k, hub in enumerate(hubs):
    at = Vector(hub) - middle
    wide = np.ptp(np.concatenate([corners_of(o) for o in parts[k]])[:, 0])
    lines.append(f"wheel {-at.x:.3f} {at.z:.3f} {at.y:.3f} {radii[k]:.3f} {wide:.3f}")
everything = [corners_of(o)[:, 1] for o in parts[-1]] + [corners_of(o)[:, 1] + hubs[k][1] - middle.y for k in range(4) for o in parts[k]]
ends = np.percentile(np.concatenate(everything), (0.02, 99.98))  # measured once more, in what is written
on_road = [(2 * radii[k], min(corners_of(o)[:, 2].min() for o in parts[k]) + hubs[k][2] - middle.z) for k in range(4)]
seen = outside(parts[-1])
bad = car_faults.faults(float(np.ptp(ends)), float(MORE.get("mass", 1500)), on_road, float(low[2]), seen)
print("OUTSIDE:", ", ".join(f"{share:.0%} {name}" for name, share, _, _ in seen[:6]))
for one in bad:
    print("FAULT:", one)
if bad:
    sys.exit(1)
with open(os.path.join(FOLDER, "car.txt"), "w") as out:
    out.write("\n".join(lines) + "\n")
wheel_near, wheel_far = NEAR // 20, FAR // 12
told = [write("body", parts[-1], NEAR - 4 * wheel_near, shining=1 / 3)]
shrink_pictures(1024)
told += [write(f"wheel_{k}", parts[k], wheel_near, shining=1 / 3) for k in range(4)]
write("body_middle", parts[-1], MIDDLE - 4 * (MIDDLE // 20))
for k in range(4):
    write(f"wheel_{k}_middle", parts[k], MIDDLE // 20)
shrink_pictures(256)
write("body_far", parts[-1], FAR - 4 * wheel_far, 0.02, TINY)
for k in range(4):
    write(f"wheel_{k}_far", parts[k], wheel_far, 0.02, TINY)
print("CAR", os.path.basename(SOURCE), "triangles of the body and the wheels before:", told, "steered:", [round(t, 2) for t in turns], "left out:", triangles(parts[9]))
print("\n".join(lines))
