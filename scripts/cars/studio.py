"""What every car needs besides its parts: the words it is called with, its materials, pictures of it, and the file it goes to."""
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

from panels import material


def materials(colour):
    material("paint", colour, 0, 0.35, coat=1)
    material("black plastic", (0.018, 0.018, 0.019), 0, 0.55)
    material("gloss black", (0.012, 0.012, 0.013), 0, 0.22)
    material("black rubber", (0.012, 0.012, 0.012), 0, 0.75)
    material("tyre rubber", (0.016, 0.016, 0.017), 0, 0.85)
    material("dark", (0.008, 0.008, 0.009), 0, 0.9)
    material("dark metal", (0.03, 0.03, 0.032), 0.4, 0.6)
    material("alloy", (0.62, 0.63, 0.65), 1, 0.42)
    material("rim silver", (0.72, 0.73, 0.75), 1, 0.28)
    material("rim black", (0.02, 0.02, 0.022), 0, 0.35)
    material("rim grey", (0.115, 0.118, 0.122), 0.35, 0.42)
    material("rim graphite", (0.085, 0.090, 0.100), 0.65, 0.24, coat=1)
    material("satin", (0.20, 0.20, 0.21), 0.8, 0.35)
    material("bumper silver", (0.20, 0.19, 0.18), 0.7, 0.45)
    material("slate", (0.075, 0.076, 0.082), 0.3, 0.40)
    material("chrome", (0.80, 0.81, 0.83), 1, 0.10)
    material("mirror", (0.85, 0.87, 0.90), 1, 0.02)
    material("glass", (0.76, 0.80, 0.78), 0, 0.02, clear=1)
    material("dark glass", (0.36, 0.38, 0.38), 0, 0.02, clear=1)
    material("clear", (0.96, 0.97, 0.98), 0, 0.02, clear=1)
    material("trim", (0.035, 0.035, 0.037), 0, 0.7)
    material("trim light", (0.32, 0.31, 0.29), 0, 0.85)
    material("cloth", (0.055, 0.056, 0.060), 0, 0.9)
    material("amber", (0.80, 0.17, 0.002), 0, 0.38, glow=0.10)
    material("red lamp", (0.38, 0.0005, 0.007), 0, 0.38, glow=0.10)  # not as smooth as it is: the sky in it would make it pink, where the real one is ribbed within
    material("dark red lamp", (0.13, 0.001, 0.003), 0, 0.30, glow=0.05)
    material("red reflector", (0.60, 0.0005, 0.010), 0, 0.42, glow=0.16)
    material("lamp prisms", (0.40, 0.41, 0.43), 0.75, 0.30)
    material("white lamp", (0.75, 0.75, 0.75), 0, 0.12, coat=1)
    material("day light", (0.95, 0.97, 1.0), 0, 0.2, glow=0.3)
    material("frosted", (0.52, 0.54, 0.58), 0, 0.30, coat=1, glow=0.04)
    material("smoky", (0.16, 0.165, 0.18), 0, 0.15, coat=1)
    material("lamp light", (0.9, 0.93, 1.0), 0, 0.1, glow=0.3)
    material("letters", (0.55, 0.56, 0.58), 0.6, 0.35)
    material("lamp bowl", (0.34, 0.35, 0.37), 1, 0.16)
    material("lens", (0.10, 0.11, 0.13), 0, 0.03, coat=1)
    material("plate", (0.78, 0.78, 0.74), 0, 0.4)


def photograph(folder, back):
    """From four sides. `back`: how far the car reaches behind its front axle."""
    scene = bpy.context.scene
    world = bpy.data.worlds.new("sky")
    scene.world = world
    if not world.node_tree:
        world.use_nodes = True
    ground = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    ground.inputs["Color"].default_value, ground.inputs["Strength"].default_value = (0.62, 0.74, 0.92, 1), 0.9
    bpy.ops.mesh.primitive_plane_add(size=60)
    floor = bpy.data.materials.new("floor")
    floor.diffuse_color = (0.2, 0.2, 0.2, 1)
    bpy.context.object.data.materials.append(floor)
    bpy.ops.object.light_add(type="SUN", rotation=(np.radians(48), np.radians(12), np.radians(-35)))
    bpy.context.object.data.energy, bpy.context.object.data.angle = 3.2, 0.02
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 40, True
    scene.render.resolution_x, scene.render.resolution_y = 1500, 850
    for name, eye, to, lens in (("front", (-4.6, -4.4, 1.75), (0, 0.25 * back, 0.92), 45), ("side", (9.5, 0.4 * back, 1.35), (0, 0.4 * back, 0.95), 55), ("rear", (4.4, back + 3.5, 2.3), (0, 0.5 * back, 0.9), 48), ("nose", (1.25, -3.1, 1.45), (0.05, -0.5, 0.90), 42)):
        bpy.ops.object.camera_add(location=eye)
        camera = bpy.context.object
        camera.rotation_euler = (Vector(to) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        camera.data.lens = lens
        scene.camera = camera
        scene.render.filepath = os.path.join(folder, name + ".png")
        bpy.ops.render.render(write_still=True)


def stand_raked(slope):
    """Everything built so far rises towards the back by `slope`: the body on its springs. Wheels are built afterwards."""
    for thing in bpy.context.scene.objects:
        there, back = np.array(thing.matrix_world), np.eye(4)
        back[2, 1] = slope
        thing.data.transform(Matrix((np.linalg.inv(there) @ back @ there).tolist()))


def build(name, parts):
    """`parts`: gets the word for the grille, and builds the car. What follows -- is FOLDER [colour=R,G,B] [name=WORD] [picture=1]."""
    words = sys.argv[sys.argv.index("--") + 1:]
    folder, more = words[0], dict(word.split("=") for word in words[1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials(tuple(float(c) for c in more.get("colour", "0.80,0.80,0.77").split(",")))
    parts(more.get("name", ""))
    os.makedirs(folder, exist_ok=True)
    places = np.array([o.matrix_world @ v.co for o in bpy.context.scene.objects for v in o.data.vertices])
    print("metres long:", round(float(np.ptp(places[:, 1])), 3))
    print("triangles", sum(len(p.vertices) - 2 for o in bpy.context.scene.objects for p in o.data.polygons))
    bpy.ops.export_scene.gltf(filepath=os.path.join(folder, name + ".glb"), export_format="GLB")
    if more.get("picture") == "1":
        photograph(folder, float(places[:, 1].max()))
