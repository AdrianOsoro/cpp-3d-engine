# Makes chest.glb: a chest of planks with iron bands and a round lid. Its pictures of colour, bumps and roughness are worked out here, and it is
# exported without tangents, as Blender does if nobody asks for them.
#   blender -b --factory-startup -P make_chest.py -- chest.glb
import math
import sys

import bpy
import numpy as np

EDGE = 256  # points of a picture each way; it covers a metre
rng = np.random.default_rng(4)


def soft(across, up):
    """Soft spots, so many across and up, that go on without a seam."""
    grid = rng.random((up, across))
    u, v = np.arange(EDGE) * across / EDGE, np.arange(EDGE) * up / EDGE
    i, j = u.astype(int), v.astype(int)
    fu, fv = ((3 - 2 * f) * f * f for f in (u - i, v - j))
    at = lambda y, x: grid[np.ix_(y % up, x % across)]
    low = at(j, i) * (1 - fu) + at(j, i + 1) * fu
    high = at(j + 1, i) * (1 - fu) + at(j + 1, i + 1) * fu
    return low + (high - low) * fv[:, None]


def picture(name, numbers, is_colour):
    image = bpy.data.images.new(name, EDGE, EDGE, is_data=not is_colour)
    image.pixels.foreach_set(np.dstack([numbers, np.ones((EDGE, EDGE, 1))]).astype(np.float32).ravel())
    image.pack()
    return image


def bumps(heights):  # in metres; the rows of a picture go up in Blender
    right = (np.roll(heights, -1, 1) - np.roll(heights, 1, 1)) * EDGE / 2
    up = (np.roll(heights, -1, 0) - np.roll(heights, 1, 0)) * EDGE / 2
    looks = np.dstack([-right, -up, np.ones_like(heights)])
    return looks / np.linalg.norm(looks, axis=2, keepdims=True) / 2 + 0.5


def material(name, colour, heights, rough, metal):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    made.use_backface_culling = True
    tree = made.node_tree
    surface = tree.nodes["Principled BSDF"]

    def shown(what, numbers, is_colour=False):
        node = tree.nodes.new("ShaderNodeTexImage")
        node.image = picture(f"{name} {what}", numbers, is_colour)
        return node.outputs[0]

    tree.links.new(shown("colour", colour, True), surface.inputs["Base Color"])
    normal = tree.nodes.new("ShaderNodeNormalMap")
    tree.links.new(shown("bumps", bumps(heights)), normal.inputs["Color"])
    tree.links.new(normal.outputs[0], surface.inputs["Normal"])
    parts = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(shown("rough", np.dstack([np.ones_like(rough), rough, np.full_like(rough, metal)])), parts.inputs[0])
    tree.links.new(parts.outputs["Green"], surface.inputs["Roughness"])
    tree.links.new(parts.outputs["Blue"], surface.inputs["Metallic"])
    return made


def finish(thing, worn):
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")
    thing.data.materials.clear()
    thing.data.materials.append(worn)
    bpy.ops.object.shade_auto_smooth(angle=math.radians(40))


def box(size, at, worn, edge=0.008):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    thing = bpy.context.object
    thing.scale = size
    bpy.ops.object.transform_apply(scale=True)
    bevel = thing.modifiers.new("edges", "BEVEL")
    bevel.width, bevel.segments = edge, 3
    bpy.ops.object.modifier_apply(modifier="edges")
    finish(thing, worn)


def half_round(radius, wide, x, worn):
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=wide, vertices=48, location=(x, 0, 0.62), rotation=(0, math.pi / 2, 0))
    thing = bpy.context.object
    bpy.ops.object.transform_apply(rotation=True, location=True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.bisect(plane_co=(0, 0, 0.62), plane_no=(0, 0, 1), clear_inner=True, use_fill=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    finish(thing, worn)


bpy.ops.wm.read_factory_settings(use_empty=True)
row = np.arange(EDGE)[:, None] * np.ones((1, EDGE))
PLANK = EDGE // 4
to_edge = np.minimum(row % PLANK, PLANK - 1 - row % PLANK)
grain = 0.6 * soft(4, 64) + 0.4 * soft(12, 128)
rounded = np.clip(to_edge / 3, 0, 1)
bright = np.array([0.8, 1, 0.88, 0.95])[(row // PLANK).astype(int)] * (0.65 + 0.5 * grain) * (0.35 + 0.65 * (to_edge > 0))
wood = material("wood", np.dstack([0.52 * bright, 0.33 * bright, 0.18 * bright]), 0.012 * np.sqrt(1 - (1 - rounded) ** 2) + 0.006 * grain, 0.55 + 0.35 * grain, 0)
dents = 0.6 * soft(14, 14) + 0.4 * soft(40, 40)
rust = np.clip((0.6 * soft(9, 9) + 0.4 * soft(50, 50) - 0.5) * 5, 0, 1)
iron = material("iron", np.dstack([0.42 + 0.05 * rust, 0.42 - 0.14 * rust, 0.43 - 0.24 * rust]), 0.02 * dents + 0.004 * rust * soft(100, 100), 0.32 + 0.55 * rust, 1)

box((1.2, 0.8, 0.6), (0, 0, 0.3), wood, 0.015)
half_round(0.4, 1.2, 0, wood)
for x in (-0.5, 0, 0.5):
    box((0.09, 0.84, 0.63), (x, 0, 0.305), iron)
    half_round(0.42, 0.09, x, iron)
box((1.24, 0.84, 0.06), (0, 0, 0.6), iron)
box((0.2, 0.06, 0.24), (0, -0.43, 0.56), iron)
bpy.ops.export_scene.gltf(filepath=sys.argv[-1], export_format="GLB", export_apply=True)
