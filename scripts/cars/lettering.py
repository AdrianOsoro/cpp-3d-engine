"""Words on a car. None is in this repository: whoever owns such a car may write on their own what stands on it."""
import bpy
import numpy as np
from mathutils import Matrix

from panels import MATERIALS


def word(name, size, at, behind=False):
    """In a plain broad type, its middle at `at`, to be read from ahead or from behind."""
    text = bpy.data.curves.new("letters", "FONT")
    text.body, text.align_x, text.align_y, text.size, text.extrude, text.bevel_depth = name, "CENTER", "CENTER", size, 0.08 * size, 0.02 * size
    text.space_character, text.offset = 1.25, 0.0293 * size
    thing = bpy.data.objects.new("letters", text)
    facing = Matrix.Rotation(np.pi, 4, "Z") if behind else Matrix.Identity(4)
    thing.matrix_world = Matrix.Translation(at) @ facing @ Matrix.Rotation(np.pi / 2, 4, "X") @ Matrix.Diagonal((1.25, 1, 1, 1))
    bpy.context.scene.collection.objects.link(thing)
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.transform(thing.matrix_world)
    mesh.materials.clear()
    mesh.materials.append(MATERIALS["letters"])
    bpy.data.objects.remove(thing)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("letters", mesh))
