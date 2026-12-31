"""Makes the people of folk.py out of MakeHuman's bodies, clothes and hair, with the add-on MPFB:

    blender --background --python people.py -- FOLDER [NAME ...]

Writes people.blend and people.png. Only assets that are in the public domain (CC0) are taken: any other stops it."""
import glob
import os
import re
import sys

import bpy
import numpy as np
from bl_ext.user_default.mpfb.services.humanservice import HumanService
from bl_ext.user_default.mpfb.services.locationservice import LocationService
from bl_ext.user_default.mpfb.services.targetservice import TargetService
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from folk import FOLK  # noqa: E402
from layers import tuck_all  # noqa: E402

FOLDER, *NAMES = sys.argv[sys.argv.index("--") + 1:]
DATA = LocationService.get_user_data()
FREE = re.compile(r"licen[cs]e:?\s+cc[ -]?0|released as cc0|^# [\w ]+ - cc0$", re.IGNORECASE | re.MULTILINE)


def asset(kind, name, ending):
    found = sorted(glob.glob(os.path.join(DATA, kind, name, "*" + ending)))
    if not found:
        raise SystemExit(f"{kind}/{name} is not in {DATA}")
    with open(found[0], encoding="utf-8", errors="replace") as file:
        if not FREE.search(file.read()):
            raise SystemExit(f"{found[0]} does not say that it is CC0")
    return found[0]


def recolour(thing, tint):
    grey, factor = (True, tint[1]) if tint[0] == "grey" else (False, tint)
    if not grey and tuple(factor) == (1, 1, 1):
        return
    for material in thing.data.materials:
        for node in material.node_tree.nodes:
            if node.type != "TEX_IMAGE" or not node.image or not any(link.to_socket.name == "Base Color" or link.to_node.type in ("MIX", "MIX_RGB") for link in node.outputs[0].links):
                continue
            picture = node.image = node.image.copy()
            dots = np.empty(len(picture.pixels), np.float32)
            picture.pixels.foreach_get(dots)
            dots = dots.reshape(-1, 4)
            if grey:
                dots[:, :3] = dots[:, :3].mean(axis=1, keepdims=True)
                dots[:, :3] /= max(float(np.median(dots[dots[:, 3] > 0.5, 0])), 0.02) if factor[0] < 1.4 else 1
            dots[:, :3] = np.clip(dots[:, :3] * np.array(factor, np.float32), 0, 1)
            picture.pixels.foreach_set(dots.ravel())
            picture.pack()


def settle(thing):
    """Makes the shape that is seen the only one: no targets, no masks. The bones stay."""
    bpy.context.view_layer.objects.active = thing
    if thing.data.shape_keys:
        bpy.ops.object.shape_key_remove(all=True, apply_mix=True)
    for modifier in list(thing.modifiers):
        if modifier.type != "ARMATURE":
            bpy.ops.object.modifier_apply(modifier=modifier.name)


def make(who):
    before = set(bpy.data.objects)
    detail = TargetService.get_default_macro_info_dict()
    detail.update({key: who[key] for key in ("gender", "age", "muscle", "weight")}, height=0.5)
    detail["race"] = dict(zip(("asian", "african", "caucasian"), who["race"]))
    body = HumanService.create_human(macro_detail_dict=detail)
    body.name = who["name"]
    rig = HumanService.add_builtin_rig(body, "game_engine")
    rig.name = who["name"] + " bones"
    HumanService.set_character_skin(asset("skins", who["skin"], ".mhmat"), body, skin_type="GAMEENGINE")
    recolour(body, who.get("skin_tint", (1, 1, 1)))
    parts = [("Eyes", "eyes", "high-poly", (1, 1, 1)), ("Eyebrows", "eyebrows", who["brow"], (1, 1, 1)), ("Eyelashes", "eyelashes", "eyelashes01", (1, 1, 1)), ("Hair", "hair", *who["hair"])]
    for kind, folder, name, tint in parts + [("Clothes", "clothes", *worn) for worn in who["wear"]]:
        thing = HumanService.add_mhclo_asset(asset(folder, name, ".mhclo"), body, asset_type=kind, subdiv_levels=0, material_type="GAMEENGINE")
        recolour(thing, tint)
        thing.name = f"{who['name']} {kind.lower()} {name}"
    new = [thing for thing in bpy.data.objects if thing not in before]
    for thing in new:
        if thing.type == "MESH":
            settle(thing)
    worn = [next(thing for thing in new if thing.name.endswith(name)) for name, _ in who["wear"]]
    gone = tuck_all([*worn, body])
    bpy.context.view_layer.update()
    seen = bpy.context.evaluated_depsgraph_get()
    heights = [vertex.co.z for vertex in body.evaluated_get(seen).data.vertices]
    rig.scale = [who["tall"] / (max(heights) - min(0, min(heights)))] * 3
    faces = sum(len(face.vertices) - 2 for thing in new if thing.type == "MESH" for face in thing.data.polygons)
    print(f"MADE {who['name']}: was {max(heights):.2f} m, is {who['tall']} m, {faces} triangles, {gone} hidden faces cut away", flush=True)
    return rig


def hang_arms(rig, degrees=36):
    for side, way in (("l", 1), ("r", -1)):
        bone = rig.pose.bones["upperarm_" + side]
        at = bone.head.copy()
        bone.matrix = Matrix.Translation(at) @ Matrix.Rotation(np.radians(degrees * way), 4, "Y") @ Matrix.Translation(-at) @ bone.matrix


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


if __name__ == "__main__":
    os.makedirs(FOLDER, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.preferences.addon_enable(module="bl_ext.user_default.mpfb")
    chosen = [who for who in FOLK if not NAMES or who["name"] in NAMES]
    for i, who in enumerate(chosen):
        rig = make(who)
        hang_arms(rig)
        rig.location.x = (i - (len(chosen) - 1) / 2) * 0.75
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(FOLDER, "people.blend"))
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
    photograph(os.path.join(FOLDER, "people.png"), 60, (0, 0, 0.93), 8.0, (1800, 850))
    photograph(os.path.join(FOLDER, "faces.png"), 60, (0, 0, 1.58), 7.6, (1800, 330))
