"""Makes the people of folk.py out of MakeHuman's bodies, clothes and hair, with the add-on MPFB:

    WALKS=FOLDER_OF_100STYLE_NEUTRAL blender --background --python people.py -- FOLDER [NAME ...]

Writes one .glb for each. Only assets that are in the public domain (CC0) are taken: any other stops it."""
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
from bones import bend_fingers, settle_bones  # noqa: E402
from folk import FOLK  # noqa: E402
from layers import tuck_all  # noqa: E402
from movements import A_SECOND, Mover  # noqa: E402
from smaller import make_smaller  # noqa: E402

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


def cut_or_whole(thing):
    """Where a picture has holes they are cut, with a sharp edge; elsewhere the surface is whole, and seen from outside only."""
    for material in thing.data.materials:
        nodes, links = material.node_tree.nodes, material.node_tree.links
        surface = next(node for node in nodes if node.type == "BSDF_PRINCIPLED")
        alpha = surface.inputs["Alpha"]
        picture = next((node.image for node in nodes if node.type == "TEX_IMAGE" and node.image and node.outputs["Alpha"].is_linked), None)
        dots = np.empty(len(picture.pixels) if picture else 4, np.float32)
        if picture:
            picture.pixels.foreach_get(dots)
        holes = picture is not None and (dots[3::4] < 0.5).mean() > 0.002
        material.use_backface_culling = not holes
        if not alpha.is_linked:
            continue
        source = alpha.links[0].from_socket
        links.remove(alpha.links[0])
        alpha.default_value = 1
        if holes:  # the exporter knows rounding to be a cut at one half
            cut = nodes.new("ShaderNodeMath")
            cut.operation = "ROUND"
            links.new(source, cut.inputs[0])
            links.new(cut.outputs[0], alpha)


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
    parts = [("Eyes", "eyes", "high-poly", (1, 1, 1)), ("Eyebrows", "eyebrows", who["brow"], who.get("brow_tint", (1, 1, 1))), ("Eyelashes", "eyelashes", "eyelashes01", (1, 1, 1)), ("Hair", "hair", *who["hair"])]
    for kind, folder, name, tint in parts + [("Clothes", "clothes", *worn) for worn in who["wear"]]:
        thing = HumanService.add_mhclo_asset(asset(folder, name, ".mhclo"), body, asset_type=kind, subdiv_levels=0, material_type="GAMEENGINE")
        recolour(thing, tint)
        thing.name = f"{who['name']} {kind.lower()} {name}"
    new = [thing for thing in bpy.data.objects if thing not in before]
    for thing in new:
        if thing.type == "MESH":
            settle(thing)
            cut_or_whole(thing)
    worn = [next(thing for thing in new if thing.name.endswith(name)) for name, _ in who["wear"]]
    gone = tuck_all([*worn, body])
    bpy.context.view_layer.update()
    seen = bpy.context.evaluated_depsgraph_get()
    heights = [vertex.co.z for vertex in body.evaluated_get(seen).data.vertices]
    rig.scale = [who["tall"] / (max(heights) - min(0, min(heights)))] * 3
    things = [thing for thing in new if thing.type == "MESH"]
    bend_fingers(rig)
    settle_bones(rig, things)
    shrink = Matrix.Scale(rig.scale[0], 4)
    rig.data.transform(shrink)
    rig.scale = (1, 1, 1)
    for thing in things:
        thing.parent = None
        thing.data.transform(shrink)
        thing.matrix_world = Matrix.Identity(4)
        thing.parent = rig
    shoes = next(thing for thing in things if thing.name.endswith(who["wear"][-1][0]))
    make_smaller(things, shoes)
    Mover(rig, soles_of(shoes, rig)).record_all(os.environ["WALKS"])
    faces = sum(len(face.vertices) - 2 for thing in things for face in thing.data.polygons)
    print(f"MADE {who['name']}: was {max(heights):.2f} m, is {who['tall']} m, {faces} triangles, {gone} hidden faces cut away", flush=True)
    return rig, things


def soles_of(shoes, rig):
    """Heel, ball and tip under each shoe, all at the height of its lowest point."""
    found = {}
    for side, way in (("left", 1), ("right", -1)):
        points = [vertex.co for vertex in shoes.data.vertices if vertex.co.x * way > 0]
        low, back, tip = min(at.z for at in points), max(at.y for at in points if at.z < 0.05), min(at.y for at in points if at.z < 0.05)
        ankle, ball = rig.data.bones[f"{side} foot"].head_local, rig.data.bones[f"{side} toes"].head_local
        found[side] = (Vector((ankle.x, back - 0.02, low)), Vector((ball.x, ball.y, low)), Vector((ball.x, tip + 0.02, low)))
    return found


def export(path, rig, things):
    bpy.ops.object.select_all(action="DESELECT")
    for thing in (rig, *things):
        thing.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_animation_mode="ACTIONS", export_yup=True, export_force_sampling=True, export_optimize_animation_size=True, export_all_influences=False, export_image_format="AUTO")


if __name__ == "__main__":
    os.makedirs(FOLDER, exist_ok=True)
    for who in FOLK:
        if NAMES and who["name"] not in NAMES:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.preferences.addon_enable(module="bl_ext.user_default.mpfb")
        bpy.context.scene.render.fps = A_SECOND
        bpy.context.scene.frame_start = 0
        export(os.path.join(FOLDER, who["name"] + ".glb"), *make(who))
