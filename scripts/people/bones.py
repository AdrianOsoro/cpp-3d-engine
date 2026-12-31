"""The bones of our people: MPFB's `game_engine` ones under names of our own, without fingers, which are bent a little and then belong to the hand."""
import bpy
import numpy as np
from mathutils import Matrix, Quaternion

NAMES = {"pelvis": "hips", "spine_01": "spine", "spine_02": "back", "spine_03": "chest", "neck_01": "neck", "head": "head"}
for short, side in (("l", "left"), ("r", "right")):
    NAMES |= {f"{old}_{short}": f"{side} {new}" for old, new in (("clavicle", "shoulder"), ("upperarm", "arm"), ("lowerarm", "forearm"), ("hand", "hand"), ("thigh", "thigh"), ("calf", "shin"), ("foot", "foot"), ("ball", "toes"))}
BENT = {"index": 17, "middle": 20, "ring": 23, "pinky": 26, "thumb": 8}  # degrees at each joint of a hand that does nothing


def way_of(bone):
    """Where it points to, in the body's own axes. Blender's bone.vector counts from its parent."""
    return (bone.tail_local - bone.head_local).normalized()


def bend_fingers(rig):
    for side in "lr":
        across = rig.data.bones[f"index_01_{side}"].head_local - rig.data.bones[f"pinky_01_{side}"].head_local
        # Towards the palm, which looks down as they are modelled. One way for the whole hand: a finger that is bent far enough points up again.
        way = 1 if across.cross(way_of(rig.data.bones[f"middle_01_{side}"])).z < 0 else -1
        beside = way_of(rig.data.bones[f"middle_01_{side}"])
        for finger, degrees in BENT.items():
            if finger != "thumb":  # next to each other, no longer spread
                bone = rig.pose.bones[f"{finger}_01_{side}"]
                at = bone.head.copy()
                closer = Quaternion().slerp((bone.tail - bone.head).normalized().rotation_difference(beside), 0.8)
                bone.matrix = Matrix.Translation(at) @ closer.to_matrix().to_4x4() @ Matrix.Translation(-at) @ bone.matrix
                bpy.context.view_layer.update()
            for joint in (1, 2, 3):
                bone = rig.pose.bones[f"{finger}_0{joint}_{side}"]
                at = bone.head.copy()
                bone.matrix = Matrix.Translation(at) @ Matrix.Rotation(np.radians(degrees) * way, 4, across) @ Matrix.Translation(-at) @ bone.matrix
                bpy.context.view_layer.update()


def settle_bones(rig, things):
    """As they are posed now is how they are at rest from now on; fingers go into the hand; the names become ours."""
    for thing in things:
        bpy.context.view_layer.objects.active = thing
        for modifier in list(thing.modifiers):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    into = {}
    for bone in rig.data.bones:
        kept = bone
        while kept and kept.name not in NAMES:
            kept = kept.parent
        into[bone.name] = NAMES[kept.name] if kept else "hips"
    for thing in things:
        names = [group.name for group in thing.vertex_groups]
        weights = []
        for vertex in thing.data.vertices:
            sums = {}
            for one in vertex.groups:
                bone = into.get(names[one.group])
                if bone and one.weight > 0:
                    sums[bone] = sums.get(bone, 0) + one.weight
            most = sorted(sums.items(), key=lambda pair: -pair[1])[:4]
            whole = sum(weight for _, weight in most)
            weights.append([(bone, weight / whole) for bone, weight in most] or [("head", 1.0)])
        thing.vertex_groups.clear()
        groups = {name: thing.vertex_groups.new(name=name) for name in NAMES.values()}
        for i, mine in enumerate(weights):
            for bone, weight in mine:
                groups[bone].add([i], weight, "REPLACE")
        thing.modifiers.new("bones", "ARMATURE").object = rig
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for side in "lr":  # to the knuckles: movements.py goes by it
        rig.data.edit_bones[f"hand_{side}"].tail = rig.data.edit_bones[f"middle_01_{side}"].head
    for bone in list(rig.data.edit_bones):
        if bone.name not in NAMES:
            rig.data.edit_bones.remove(bone)
    for bone in rig.data.edit_bones:
        bone.use_connect = False
        bone.name = NAMES[bone.name]
    bpy.ops.object.mode_set(mode="OBJECT")
    for bone in rig.pose.bones:
        bone.rotation_mode = "QUATERNION"
