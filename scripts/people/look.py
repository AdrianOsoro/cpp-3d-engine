"""Pictures of the people that people.py has made: side by side, and one of them through a movement.

    blender --background --python look.py -- FOLDER [NAME MOVEMENT]

Writes FOLDER/people.png and faces.png, or NAME-MOVEMENT.png with eight moments of it from the side."""
import glob
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

FOLDER, *REST = sys.argv[sys.argv.index("--") + 1:]


def bring(path, across, movement, share):
    before = set(bpy.data.objects), set(bpy.data.actions)
    bpy.ops.import_scene.gltf(filepath=path)
    rig = next(thing for thing in bpy.data.objects if thing not in before[0] and thing.type == "ARMATURE")
    action = next(action for action in bpy.data.actions if action not in before[1] and action.name.split(".")[0] == movement)
    for track in list(rig.animation_data.nla_tracks):
        rig.animation_data.nla_tracks.remove(track)
    rig.animation_data.action = action
    rig.animation_data.action_slot = action.slots[0]
    # Every one at a moment of its own: the keys are pushed along, for there is one clock.
    for curve in action.layers[0].strips[0].channelbags[0].fcurves:
        for key in curve.keyframe_points:
            key.co.x -= share * action.frame_range[1] - 1
    rig.location.x = across
    return rig


def light():
    bpy.ops.mesh.primitive_plane_add(size=60)
    scene = bpy.context.scene
    scene.world = bpy.data.worlds.new("sky")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.7, 0.8, 0.95, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 3, (0.8, 0.1, 0.5)
    scene.collection.objects.link(sun)
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 16, True
    scene.render.threads_mode, scene.render.threads = "FIXED", 5
    scene.view_settings.view_transform = "Standard"


def photograph(path, wide, looks_at, far, size, turned=0.0):
    scene = bpy.context.scene
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.lens = wide
    camera.location = Vector(looks_at) + Vector((np.sin(turned) * far, -np.cos(turned) * far, 0.25))
    camera.rotation_euler = (Vector(looks_at) - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.fps = 30
if REST:
    name, movement = REST
    for i in range(8):
        rig = bring(os.path.join(FOLDER, name + ".glb"), (i - 3.5) * 0.95, movement, i / 8)
        rig.rotation_mode = "XYZ"
        rig.rotation_euler.z = np.pi / 2
else:
    paths = sorted(glob.glob(os.path.join(FOLDER, "*.glb")))
    for i, path in enumerate(paths):
        bring(path, (i - (len(paths) - 1) / 2) * 0.75, "walk", i * 0.37 % 1)
bpy.context.scene.frame_set(1)
light()
if REST:
    photograph(os.path.join(FOLDER, "-".join(REST) + ".png"), 50, (0, 0, 0.93), 11.5, (1900, 520))
else:
    photograph(os.path.join(FOLDER, "people.png"), 60, (0, 0, 0.93), 8.0, (1800, 850))
    photograph(os.path.join(FOLDER, "faces.png"), 60, (0, 0, 1.58), 7.6, (1800, 330))
