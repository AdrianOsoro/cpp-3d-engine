"""Makes person.glb, somebody of our own with bones: 1.8 m tall, dressed, who can stand, walk, run, jump and wave.

    blender --background --factory-startup --python make_person.py -- person.glb

The body is melted together from balls (Blender's metaballs), each piece of clothing by itself, so that a sleeve ends in an edge. How far hip, knee and
ankle bend in a step follows the usual curves of gait analysis, rounded; the rest is by eye. The hips are then put so high that the lowest foot just touches.
"""
import math
import sys

import bmesh
import bpy
from mathutils import Matrix, Quaternion, Vector

OUT = sys.argv[sys.argv.index("--") + 1]
A_SECOND = 30
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.fps = A_SECOND

# Blender: z is up, and the person looks to -y. Left is +x.
JOINTS = {
    "hips": ((0, 0, 0.95), (0, 0, 1.08), None),
    "spine": ((0, 0, 1.08), (0, 0.01, 1.24), "hips"),
    "chest": ((0, 0.01, 1.24), (0, 0.015, 1.47), "spine"),
    "neck": ((0, 0.015, 1.47), (0, 0, 1.57), "chest"),
    "head": ((0, 0, 1.57), (0, 0, 1.80), "neck"),
}
for side, s in (("left", 1), ("right", -1)):
    JOINTS.update({
        f"{side} shoulder": ((0.03 * s, 0.01, 1.42), (0.17 * s, 0.01, 1.43), "chest"),
        f"{side} arm": ((0.17 * s, 0.01, 1.43), (0.345 * s, 0.015, 1.225), f"{side} shoulder"),
        f"{side} forearm": ((0.345 * s, 0.015, 1.225), (0.51 * s, -0.01, 1.03), f"{side} arm"),
        f"{side} hand": ((0.51 * s, -0.01, 1.03), (0.59 * s, -0.025, 0.935), f"{side} forearm"),
        f"{side} thigh": ((0.09 * s, 0, 0.93), (0.1 * s, -0.01, 0.5), "hips"),
        f"{side} shin": ((0.1 * s, -0.01, 0.5), (0.1 * s, 0.02, 0.085), f"{side} thigh"),
        f"{side} foot": ((0.1 * s, 0.02, 0.085), (0.105 * s, -0.12, 0.025), f"{side} shin"),
        f"{side} toes": ((0.105 * s, -0.12, 0.025), (0.108 * s, -0.19, 0.02), f"{side} foot"),
    })

armature = bpy.data.objects.new("person", bpy.data.armatures.new("person"))
bpy.context.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
for name, (head, tail, parent) in JOINTS.items():
    bone = armature.data.edit_bones.new(name)
    bone.head, bone.tail = head, tail
    if parent:
        bone.parent = armature.data.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")


def material(name, colour, rough):
    made = bpy.data.materials.new(name)
    made.use_backface_culling = True
    surface = made.node_tree.nodes["Principled BSDF"]
    surface.inputs["Base Color"].default_value = (*colour, 1)
    surface.inputs["Roughness"].default_value = rough
    return made


def melted(name, of, balls, fine, triangles):
    """`balls`: from, to, radius there and here, how flat (front to back)."""
    data = bpy.data.metaballs.new(name)
    data.resolution = fine
    data.threshold = 0.6
    for start, end, first, last, flat in balls:
        a, b = Vector(start), Vector(end)
        steps = max(2, round((b - a).length / (0.35 * min(first, last)))) if a != b else 1
        for i in range(steps):
            t = i / (steps - 1) if steps > 1 else 0
            one = data.elements.new(type="ELLIPSOID")
            one.co = a.lerp(b, t)
            one.radius = 1.0
            r = (first + (last - first) * t) * 1.36  # so that the surface lies about there where such balls overlap
            one.size_x, one.size_y, one.size_z = r, r * flat, r
            one.stiffness = 2.0
    thing = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(thing)
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(thing)
    solid = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(solid)
    mesh.materials.clear()
    mesh.materials.append(of)
    smooth = solid.modifiers.new("smooth", "SMOOTH")
    smooth.iterations = 4
    fewer = solid.modifiers.new("fewer", "DECIMATE")
    fewer.ratio = min(1.0, triangles / (2 * len(mesh.polygons)))
    fewer.use_symmetry, fewer.symmetry_axis = True, "X"
    again = solid.modifiers.new("without folds", "SMOOTH")
    again.factor, again.iterations = 0.3, 2
    finished = bpy.data.meshes.new_from_object(solid.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    solid.modifiers.clear()
    solid.data = finished
    finished.shade_smooth()
    return solid


def both(balls):
    return [ball for s in (1, -1) for ball in [((a[0] * s, *a[1:]), (b[0] * s, *b[1:]), r, q, f) for a, b, r, q, f in balls]]


SKIN = material("skin", (0.46, 0.24, 0.15), 0.5)
SHIRT = material("shirt", (0.06, 0.19, 0.42), 0.85)
TROUSERS = material("trousers", (0.09, 0.085, 0.08), 0.8)
SHOES = material("shoes", (0.55, 0.53, 0.5), 0.45)
HAIR = material("hair", (0.025, 0.016, 0.01), 0.55)
EYES = material("eyes", (0.012, 0.01, 0.01), 0.12)

parts = [
    melted("skin", SKIN, [
        ((0, 0.012, 1.44), (0, 0.004, 1.56), 0.056, 0.054, 1.0),
        ((0, 0.006, 1.705), (0, 0.006, 1.705), 0.118, 0.118, 1.1),
        ((0, -0.018, 1.645), (0, -0.034, 1.605), 0.074, 0.052, 1.0),
        ((0, -0.097, 1.668), (0, -0.108, 1.65), 0.0125, 0.017, 1.0),
        *both([
            ((0.084, 0.014, 1.687), (0.083, 0.012, 1.664), 0.0165, 0.0125, 1.25),
            ((0.30, 0.014, 1.278), (0.345, 0.015, 1.225), 0.043, 0.041, 1.0),
            ((0.345, 0.015, 1.225), (0.51, -0.01, 1.03), 0.043, 0.028, 1.0),
            ((0.515, -0.012, 1.022), (0.553, -0.02, 0.978), 0.03, 0.036, 0.62),
            ((0.558, -0.004, 0.965), (0.602, -0.016, 0.905), 0.0145, 0.0115, 1.0),
            ((0.566, -0.02, 0.968), (0.612, -0.03, 0.905), 0.0145, 0.0115, 1.0),
            ((0.564, -0.037, 0.965), (0.602, -0.046, 0.908), 0.0135, 0.011, 1.0),
            ((0.522, -0.045, 1.0), (0.535, -0.068, 0.95), 0.0155, 0.012, 1.0),
        ]),
    ], 0.011, 4000),
    melted("shirt", SHIRT, [
        ((0, 0.004, 0.86), (0, 0.004, 1.08), 0.134, 0.124, 0.84),
        ((0, 0.004, 1.08), (0, 0.012, 1.30), 0.122, 0.142, 0.78),
        ((0, 0.012, 1.30), (0, 0.014, 1.40), 0.142, 0.115, 0.80),
        ((0, 0.014, 1.44), (0, 0.012, 1.475), 0.08, 0.066, 0.95),
        *both([
            ((0.07, 0.004, 0.85), (0.06, 0.004, 1.06), 0.122, 0.104, 0.90),
            ((0.06, 0.004, 1.06), (0.075, 0.012, 1.32), 0.104, 0.11, 0.85),
            ((0.09, 0.012, 1.40), (0.165, 0.012, 1.42), 0.078, 0.068, 0.95),
            ((0.17, 0.011, 1.418), (0.285, 0.014, 1.296), 0.064, 0.056, 1.0),
        ]),
    ], 0.014, 2600),
    melted("trousers", TROUSERS, [
        ((0, 0.004, 0.97), (0, 0.004, 0.90), 0.118, 0.10, 0.86),
        *both([
            ((0.06, 0.004, 0.96), (0.085, 0.004, 0.86), 0.10, 0.092, 0.98),
            ((0.09, 0.002, 0.88), (0.1, -0.008, 0.5), 0.088, 0.062, 1.02),
            ((0.1, -0.008, 0.5), (0.1, 0.012, 0.34), 0.062, 0.058, 1.05),
            ((0.1, 0.012, 0.34), (0.1, 0.018, 0.10), 0.058, 0.05, 1.05),
        ]),
    ], 0.014, 2400),
    melted("shoes", SHOES, both([
        ((0.1, 0.03, 0.095), (0.1, 0.035, 0.05), 0.043, 0.043, 1.05),
        ((0.1, 0.03, 0.043), (0.105, -0.10, 0.04), 0.044, 0.045, 1.0),
        ((0.105, -0.10, 0.038), (0.107, -0.165, 0.034), 0.044, 0.036, 1.0),
    ]), 0.011, 1300),
    melted("hair", HAIR, [
        ((0, 0.026, 1.728), (0, 0.026, 1.728), 0.124, 0.124, 1.08),
        ((0, -0.035, 1.772), (0.03, -0.045, 1.774), 0.054, 0.052, 1.0),
        ((0, 0.07, 1.68), (0, 0.066, 1.63), 0.076, 0.056, 0.85),
    ], 0.012, 1200),
]
for s in (1, -1):
    # Set into the face, wherever that has come to lie.
    met, face, _, _ = parts[0].ray_cast(Vector((0.033 * s, -1, 1.69)), Vector((0, 1, 0)))
    assert met, "there is no face where the eyes should be"
    bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=0.0125, location=(0.033 * s, face.y + 0.0065, 1.69))
    eye = bpy.context.object
    eye.data.materials.append(EYES)
    eye.data.shade_smooth()
    parts.append(eye)


def cut_below(thing, high):
    """The hem of a shirt that hangs over the trousers."""
    mesh = bmesh.new()
    mesh.from_mesh(thing.data)
    cut = bmesh.ops.bisect_plane(mesh, geom=[*mesh.verts, *mesh.edges, *mesh.faces], plane_co=(0, 0, high), plane_no=(0, 0, 1), clear_inner=True)
    bmesh.ops.holes_fill(mesh, edges=[edge for edge in cut["geom_cut"] if isinstance(edge, bmesh.types.BMEdge)])
    bmesh.ops.triangulate(mesh, faces=mesh.faces)
    for face in mesh.faces:
        face.smooth = face.calc_center_median().z > high + 1e-4
    mesh.to_mesh(thing.data)
    mesh.free()


def flatten_soles(thing):
    for corner in thing.data.vertices:
        corner.co.z = max(corner.co.z, 0.0)


flatten_soles(parts[3])
cut_below(parts[1], 0.885)

# Which bones each corner follows: Blender's own reckoning, by how warm each bone would make it. Head, hair and eyes follow the head alone.
for part in parts:
    bpy.ops.object.select_all(action="DESELECT")
    part.select_set(True)
    armature.select_set(True)
    bpy.context.view_layer.objects.active = armature
    if part.name.startswith(("hair", "Sphere")):
        bpy.ops.object.parent_set(type="ARMATURE")
        part.vertex_groups.new(name="head").add(range(len(part.data.vertices)), 1.0, "REPLACE")
    else:
        bpy.ops.object.parent_set(type="ARMATURE_AUTO")
        lonely = [corner.index for corner in part.data.vertices if not corner.groups]
        assert not lonely, f"{part.name}: {len(lonely)} corners follow nobody"
bpy.ops.object.select_all(action="DESELECT")
for part in parts:
    part.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
body = bpy.context.object
body.name = "body"
body.data.validate()
bpy.context.view_layer.objects.active = body
bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)

# --- Movements -------------------------------------------------------------------------------------------------------------------------------------

BONES = armature.pose.bones
for bone in BONES:
    bone.rotation_mode = "QUATERNION"


def curve(points, t):
    """Through (when, value) for one round, smoothly (Catmull and Rom), the last point being the first again."""
    t %= 1.0
    n = len(points)
    i = max(k for k in range(n) if points[k][0] <= t)
    at = lambda k: (points[k % n][0] + k // n, points[k % n][1])
    (t0, v0), (t1, v1), (t2, v2), (t3, v3) = at(i - 1), at(i), at(i + 1), at(i + 2)
    u = (t - t1) / (t2 - t1)
    m1, m2 = (v2 - v0) / (t2 - t0) * (t2 - t1), (v3 - v1) / (t3 - t1) * (t2 - t1)
    return (2 * u**3 - 3 * u**2 + 1) * v1 + (u**3 - 2 * u**2 + u) * m1 + (3 * u**2 - 2 * u**3) * v2 + (u**3 - u**2) * m2


class Stance:
    """Turns of bones about the person's own axes: x to the left, y to the back, z up. Degrees."""

    def __init__(self):
        self.turns = {bone.name: Quaternion() for bone in BONES}
        self.hips = Vector()

    def turn(self, name, axis, degrees):
        way = Vector({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis])
        self.turns[name] = Quaternion(way, math.radians(degrees)) @ self.turns[name]

    def arms_down(self, out=12):
        """They are modelled held out, for the sake of the armpits."""
        for side, s in (("left", 1), ("right", -1)):
            self.turn(f"{side} arm", "y", (40.5 - out) * s)

    def bend_elbow(self, side, degrees):
        """About the axis that lies across the forearm as it was modelled, and points to the left once the arm hangs down."""
        along = (Vector(JOINTS[f"{side} forearm"][1]) - Vector(JOINTS[f"{side} forearm"][0])).normalized()
        across = Vector((-along.z, 0, along.x)).normalized()
        self.turns[f"{side} forearm"] = Quaternion(across, math.radians(-degrees)) @ self.turns[f"{side} forearm"]

    def put(self):
        for bone in BONES:
            rest = bone.bone.matrix_local.to_quaternion()
            bone.rotation_quaternion = rest.inverted() @ self.turns[bone.name] @ rest
            bone.location = rest.inverted() @ self.hips if bone.name == "hips" else Vector()
        bpy.context.view_layer.update()

    def lowest(self):
        """Of heels, balls and toes."""
        self.put()
        points = []
        for side, s in (("left", 1), ("right", -1)):
            moved = lambda name, at: BONES[name].matrix @ BONES[name].bone.matrix_local.inverted() @ Vector(at)
            points += [moved(f"{side} foot", (0.1 * s, 0.07, 0)).z, moved(f"{side} foot", (0.105 * s, -0.12, 0)).z, moved(f"{side} toes", (0.107 * s, -0.19, 0)).z]
        return min(points)

    def stand(self, above=0.0):
        self.hips.z += above - self.lowest()


def leg(stance, side, hip, knee, ankle, toes=0.0):
    stance.turn(f"{side} thigh", "x", -hip)  # forward
    stance.turn(f"{side} shin", "x", knee)
    stance.turn(f"{side} foot", "x", -ankle)  # the toes up
    stance.turn(f"{side} toes", "x", -toes)


WALK = dict(
    hip=[(0, 27), (0.12, 24), (0.3, 5), (0.5, -11), (0.6, -3), (0.72, 18), (0.86, 30)],
    knee=[(0, 4), (0.12, 17), (0.28, 7), (0.4, 5), (0.5, 12), (0.6, 36), (0.72, 60), (0.86, 28), (0.95, 5)],
    ankle=[(0, 1), (0.07, -6), (0.2, 3), (0.42, 11), (0.52, 2), (0.61, -17), (0.72, -4), (0.84, 1)],
    toes=[(0, 5), (0.1, 0), (0.4, 0), (0.55, 28), (0.63, 12), (0.75, 4)],
)
RUN = dict(
    hip=[(0, 36), (0.15, 18), (0.36, -12), (0.45, -9), (0.6, 22), (0.75, 50), (0.9, 45)],
    knee=[(0, 16), (0.13, 38), (0.3, 20), (0.38, 18), (0.5, 62), (0.65, 105), (0.8, 74), (0.94, 20)],
    ankle=[(0, 4), (0.15, 21), (0.36, -24), (0.46, -14), (0.7, 0), (0.9, 4)],
    toes=[(0, 4), (0.12, 0), (0.26, 8), (0.36, 30), (0.45, 8), (0.7, 0)],
)


def gait(curves, t, run):
    stance = Stance()
    stance.arms_down(14 if run else 9)
    for side, at in (("left", t), ("right", t + 0.5)):
        leg(stance, side, *(curve(curves[name], at) for name in ("hip", "knee", "ankle", "toes")))
    swing = math.cos(2 * math.pi * (t - 0.02))  # 1: the left leg is in front, and so the right arm
    wide, bent = (34, 84) if run else (19, 17)
    for side, s in (("left", 1), ("right", -1)):
        fore = -s * swing
        stance.turn(f"{side} arm", "x", -wide * fore + (12 if run else 2))
        stance.bend_elbow(side, bent + (12 if run else 9) * fore)
        stance.turn(f"{side} forearm", "z", 16 * s if run else 6 * s)
    twist = 9 if run else 5
    stance.turn("hips", "z", -twist * swing)
    stance.turn("hips", "y", (3.5 if run else 3) * math.sin(2 * math.pi * t))
    stance.turn("spine", "z", twist * swing)
    stance.turn("chest", "z", twist * 1.1 * swing)
    stance.turn("head", "z", -twist * 1.1 * swing)
    stance.turn("spine", "y", -(3.5 if run else 3) * math.sin(2 * math.pi * t))
    stance.turn("hips", "x", 4 if run else 1)
    stance.turn("spine", "x", 5 if run else 1)
    stance.turn("neck", "x", -4 if run else 0)
    stance.hips.x = (0.012 if run else 0.02) * math.sin(2 * math.pi * t)
    above = 0.0
    if run:  # both feet are in the air from 0.38 to 0.5 of each half
        half = (t % 0.5) / 0.5
        flight = (half - 0.76) / 0.24
        above = 0.028 * 4 * flight * (1 - flight) if flight > 0 else 0.0
    stance.stand(above)
    return stance


def breath(t, stance=None):
    stance = stance or Stance()
    stance.arms_down(8)
    full = 0.5 - 0.5 * math.cos(2 * math.pi * 2 * t)
    sway = math.sin(2 * math.pi * t)
    stance.turn("hips", "y", 0.8 * sway)
    stance.turn("left thigh", "y", -0.8 * sway - 2.0)
    stance.turn("right thigh", "y", -0.8 * sway + 2.0)
    stance.turn("left foot", "y", 2.0)
    stance.turn("right foot", "y", -2.0)
    stance.turn("chest", "x", -1.6 * full)
    stance.turn("head", "x", 1.2 * full)
    stance.turn("head", "z", 5 * math.sin(2 * math.pi * t + 0.6))
    for side, s in (("left", 1), ("right", -1)):
        stance.turn(f"{side} shoulder", "y", -1.8 * full * s)
        stance.bend_elbow(side, 12 + 1.5 * full)
        leg(stance, side, 2, 4, 2)
    return stance


def idle(t):
    stance = breath(t)
    stance.stand()
    return stance


def wave(t):
    stance = breath(t)
    stance.turn("right shoulder", "y", 14)
    stance.turn("right arm", "y", 118)
    stance.turn("right arm", "x", -14)
    stance.turn("right forearm", "x", 10)
    stance.turn("right forearm", "y", 48 + 20 * math.sin(2 * math.pi * 3 * t))
    stance.turn("right hand", "y", 8 * math.sin(2 * math.pi * 3 * t - 0.8))
    stance.turn("head", "z", -8)
    stance.stand()
    return stance


def air(crouch, arms, toes_down):
    """In the air or just after it. `crouch`: how far the legs are drawn up; `arms`: how far they are thrown forward and up."""
    stance = Stance()
    stance.arms_down(14)
    for side in ("left", "right"):
        more = 1 if side == "left" else 0.72
        leg(stance, side, 60 * crouch * more, 92 * crouch * more, 28 * crouch * more - 32 * toes_down, 0)
        stance.turn(f"{side} arm", "x", -62 * arms * (1 if side == "right" else 0.8))
        stance.bend_elbow(side, 26 + 30 * abs(arms))
    stance.turn("hips", "x", 20 * crouch)
    stance.turn("spine", "x", 10 * crouch)
    stance.turn("neck", "x", -16 * crouch)
    stance.stand()
    return stance


def through(points, t):
    """From the first to the last (when, value), at rest at each."""
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            u = (t - t0) / (t1 - t0)
            return v0 + (v1 - v0) * u * u * (3 - 2 * u)
    return points[-1][1]


def jump(t):
    """The game lifts the person, and the feet leave the ground as it begins. It ends ready to land, and stays so."""
    return air(through([(0, 0.12), (0.25, 0.15), (0.55, 0.62), (1.0, 0.22)], t), through([(0, 0.2), (0.3, 1.0), (0.6, 0.8), (1.0, 0.45)], t), through([(0, 1.0), (0.4, 0.6), (1.0, 0.25)], t))


def land(t):
    """Down into the knees and up again."""
    return air(through([(0, 0.25), (0.28, 0.85), (0.6, 0.45), (1.0, 0.04)], t), through([(0, 0.4), (0.3, -0.25), (1.0, 0.0)], t), 0)


def record(name, seconds, of, goes_round):
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    armature.animation_data_create()
    armature.animation_data.action = action
    frames = round(seconds * A_SECOND)
    last = {}
    for frame in range(frames + 1):
        t = frame / frames
        stance = of(0.0 if goes_round and frame == frames else t)
        stance.put()
        for bone in BONES:
            if bone.name in last and last[bone.name].dot(bone.rotation_quaternion) < 0:
                bone.rotation_quaternion.negate()
            last[bone.name] = bone.rotation_quaternion.copy()
            bone.keyframe_insert("rotation_quaternion", frame=frame)
        BONES["hips"].keyframe_insert("location", frame=frame)
    return action


def steadied(of, seconds, stands):
    """The movement with hips that hurry and wait within each step, as those of people do, so that whatever stands on the ground does not slide. `stands`: from
    when to when the left foot carries, in shares of a round; the right one does half a round later. Also returns how fast the ground goes by, in m/s."""
    parts = 240  # of half a round
    points = [("left foot", (0.1, 0.07, 0)), ("left foot", (0.105, -0.12, 0)), ("left toes", (0.107, -0.19, 0))]
    where = []
    for i in range(parts + 1):
        of(i / parts / 2).put()
        where.append([BONES[name].matrix @ BONES[name].bone.matrix_local.inverted() @ Vector(at) for name, at in points])
    went = []  # to the back, of the lowest point, or None in the air
    for before, after in zip(where, where[1:]):
        t = len(went) / parts / 2
        lowest = min(range(len(points)), key=lambda k: before[k].z + after[k].z)
        went.append(after[lowest].y - before[lowest].y if stands[0] <= t < stands[1] else None)
    even = sum(w for w in went if w is not None) / sum(w is not None for w in went)
    shift = [0.0]
    for w in went:
        shift.append(shift[-1] + (even - w if w is not None else 0.0))
    middle = sum(shift[:-1]) / parts

    def steady(t):
        stance = of(t)
        at = (t % 0.5) * 2 * parts
        i = min(int(at), parts - 1)
        stance.hips.y += shift[i] + (shift[i + 1] - shift[i]) * (at - i) - middle
        return stance

    print(f"{of.__name__}: {even * parts * 2 / seconds:.3f} m/s, the hips go {max(shift) - min(shift):.3f} m to and fro")
    return steady


bpy.context.scene.frame_start = 0


def walk(t):
    return gait(WALK, t, False)


def run(t):
    return gait(RUN, t, True)


WALK_TAKES, RUN_TAKES = 32 / A_SECOND, 21 / A_SECOND
record("idle", 4.0, idle, True)
record("walk", WALK_TAKES, steadied(walk, WALK_TAKES, (0.0, 0.5)), True)
record("run", RUN_TAKES, steadied(run, RUN_TAKES, (0.0, 0.38)), True)
record("wave", 4.0, wave, True)
record("jump", 0.7, jump, False)
record("land", 0.5, land, False)
Stance().put()
print("TRIANGLES", sum(len(face.vertices) - 2 for face in body.data.polygons), "BONES", len(BONES))
bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_animation_mode="ACTIONS", export_yup=True, export_force_sampling=True, export_optimize_animation_size=True, export_all_influences=False, export_texcoords=False)
