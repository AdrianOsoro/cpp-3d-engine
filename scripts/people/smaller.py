"""Keeps a person small enough for a crowd and for the repository: so many triangles and dots for each piece, and pictures without holes as JPEG."""
import os
import tempfile

import bpy

MOST = {"body": 7000, "hair": 5000, "clothes": 4500, "shoes": 1800, "eyes": 500, "eyebrows": 400, "eyelashes": 500}  # triangles
WIDEST = {"body": 1024, "hair": 512, "clothes": 768, "shoes": 384, "eyes": 256, "eyebrows": 256, "eyelashes": 256}  # dots


def fewer_triangles(thing, sort):
    now = sum(len(face.vertices) - 2 for face in thing.data.polygons)
    if now <= MOST[sort]:
        return
    bpy.context.view_layer.objects.active = thing
    less = thing.modifiers.new("less", "DECIMATE")
    less.ratio, less.use_collapse_triangulate = MOST[sort] / now, True
    bpy.ops.object.modifier_move_to_index(modifier=less.name, index=0)
    bpy.ops.object.modifier_apply(modifier=less.name)


def smaller_pictures(thing, sort):
    for material in thing.data.materials:
        surface = next(node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
        holed = surface.inputs["Alpha"].is_linked
        for node in material.node_tree.nodes:
            picture = node.image if node.type == "TEX_IMAGE" else None
            if picture is None or picture.get("small"):
                continue
            if max(picture.size) > WIDEST[sort]:
                picture.scale(*(max(1, side * WIDEST[sort] // max(picture.size)) for side in picture.size))
            colours = picture.colorspace_settings.name
            with tempfile.TemporaryDirectory() as folder:
                keeps_holes = holed and node.outputs["Alpha"].is_linked
                path = os.path.join(folder, "picture." + ("png" if keeps_holes else "jpg"))
                picture.filepath_raw, picture.file_format = path, "PNG" if keeps_holes else "JPEG"
                picture.save(filepath=path, quality=88)
                small = bpy.data.images.load(path)
                small.pack()
            small.colorspace_settings.name = colours
            small["small"] = True
            node.image = small


def make_smaller(things, shoes):
    for thing in things:
        words = thing.name.split()
        sort = "shoes" if thing == shoes else words[1] if len(words) > 1 and words[1] in MOST else "body"
        fewer_triangles(thing, sort)
        smaller_pictures(thing, sort)
