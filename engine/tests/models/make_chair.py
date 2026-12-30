"""Makes chair.glb in Blender, a chair of our own: what a person would model there, with Blender's own tools and its own exporter. So the
converter is tested with a file as they really come, not only with those that we wrote ourselves.

Run it only to change the chair (made with Blender 5.3): blender --background --factory-startup --python make_chair.py
"""
import math
import pathlib
import random

import bpy

EDGE = 256
bpy.ops.wm.read_factory_settings(use_empty=True)
chance = random.Random(7)


def wood_picture():
    """Long grain along the picture's height, going on without a seam at its edges."""
    waves = [(chance.randint(3, 40), chance.randint(-2, 2), chance.random() * math.tau, chance.random()) for _ in range(24)]
    points = []
    for y in range(EDGE):
        for x in range(EDGE):
            grain = sum(a * math.sin(math.tau * (n * x + m * y) / EDGE + p) for n, m, p, a in waves) / 6
            bright = 0.85 + 0.13 * max(-1.0, min(1.0, grain))
            points += [0.60 * bright, 0.40 * bright, 0.23 * bright, 1.0]
    picture = bpy.data.images.new("wood", EDGE, EDGE)
    picture.pixels = points
    picture.pack()
    return picture


def material(name, colour, metal, rough, picture=None):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    made.use_backface_culling = True  # nothing of it is a thin sheet; Blender would say that both sides are to be seen
    surface = next(n for n in made.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    surface.inputs["Base Color"].default_value = (*colour, 1)
    surface.inputs["Metallic"].default_value = metal
    surface.inputs["Roughness"].default_value = rough
    if picture:
        node = made.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = picture
        made.node_tree.links.new(node.outputs["Color"], surface.inputs["Base Color"])
    return made


WOOD = material("wood", (1, 1, 1), 0, 0.45, wood_picture())
CLOTH = material("cloth", (0.45, 0.04, 0.05), 0, 0.9)
STEEL = material("steel", (0.56, 0.57, 0.58), 1, 0.3)
whole = bpy.data.objects.new("chair", None)
bpy.context.collection.objects.link(whole)


def finish(thing, name, look, edge):
    thing.name = name
    thing.parent = whole
    thing.data.materials.append(look)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if edge:
        rounded = thing.modifiers.new("rounded", "BEVEL")
        rounded.width, rounded.segments = edge, 3
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(40))


def block(name, size, at, look, edge=0.006, tilt=0.0):
    """Its grain runs along its longest side, 40 cm to a picture."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=at, rotation=(tilt, 0, 0))
    thing = bpy.context.object
    thing.scale = size
    finish(thing, name, look, edge)
    long = max(range(3), key=lambda k: size[k])
    places = thing.data.uv_layers.active.data
    for face in thing.data.polygons:
        looks = max(range(3), key=lambda k: abs(face.normal[k]))
        flat = [k for k in range(3) if k != looks]
        up = long if long in flat else flat[1]
        side = next(k for k in flat if k != up)
        for corner in face.loop_indices:
            at_corner = thing.data.vertices[thing.data.loops[corner].vertex_index].co
            places[corner].uv = (at_corner[side] / 0.4 + at[0], at_corner[up] / 0.4 + at[1])


# Blender's up is z, and its front looks to -y.
block("seat", (0.44, 0.42, 0.03), (0, 0, 0.44), WOOD, 0.01)
for x in (-0.19, 0.19):
    block("front leg", (0.04, 0.04, 0.415), (x, -0.18, 0.2225), WOOD)
    block("back leg", (0.04, 0.04, 0.415), (x, 0.18, 0.2225), WOOD)
    block("post", (0.035, 0.03, 0.47), (x, 0.215, 0.68), WOOD, tilt=-0.1)
    block("side rail", (0.025, 0.32, 0.03), (x, 0, 0.2), WOOD)
    for y in (-0.18, 0.18):
        bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.024, depth=0.015, location=(x, y, 0.0075))
        finish(bpy.context.object, "foot", STEEL, 0.003)
for z in (0.66, 0.76, 0.86):
    block("slat", (0.36, 0.015, 0.06), (0, 0.213 + (z - 0.68) * math.tan(0.1), z), WOOD, 0.004, tilt=-0.1)

bpy.ops.mesh.primitive_cube_add(size=1, location=(0, -0.005, 0.475))
cushion = bpy.context.object
cushion.scale = (0.4, 0.38, 0.06)
finish(cushion, "cushion", CLOTH, 0)
soft = cushion.modifiers.new("soft", "SUBSURF")
soft.levels = soft.render_levels = 3
edges = cushion.data.attributes.new("crease_edge", "FLOAT", "EDGE")
for edge in edges.data:
    edge.value = 0.6
bpy.ops.object.shade_smooth()

bpy.ops.export_scene.gltf(filepath=str(pathlib.Path(__file__).resolve().with_name("chair.glb")), export_format="GLB", export_apply=True)
