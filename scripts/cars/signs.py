"""What is written on a car: names, emblems, lettering. None is in this repository. Whoever builds such a car for themselves keeps them in a folder of their own,
one file FOLDER/CAR.json per car, and gives that folder to scripts/build-cars.sh as SIGNS=FOLDER.

A file is {"instead": [names of plain parts that make way], "signs": [sign, ...]}, and a sign:
  "from": "ahead", "behind", "left" or "right": where one stands to read it. "both": on either side, read from there
  "at": its middle, in metres: (to the reader's right, up) seen from ahead or behind; (back from the front axle, up) seen from a side
  "on": only parts whose name begins so carry it, for instance "garnish"; else whatever comes first. "off": so far before them it stands
  "around": [radius, angle]: it runs round "at", as the letters on a tyre do; its middle so many degrees clockwise from the top. It follows the surface point by point
  "follows": true: it bends with the surface too, but stays straight, as rings on a badge that swells out
  "shape": what it is made of, a file next to this one with a list of layers, or that list itself. "wide": the whole is made as wide as this
A layer is a flat piece: "stuff" (a material), "low" and "high" (from where to where it stands up, in metres), and either
  "lines": closed lines, (right, up), a line within another is a hole; "round": how far their corners are rounded, or
  "word", with "font" (a file), "tall" (its capital letters), "wide" and "middle"; and for either "grow": so much broader all round."""
import json
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

from panels import MATERIALS, rounded

TOWARDS = {"ahead": ((1, 0, 0), (0, -1, 0)), "behind": ((-1, 0, 0), (0, 1, 0)), "left": ((0, 1, 0), (1, 0, 0)), "right": ((0, -1, 0), (-1, 0, 0))}  # the reader's right, and out of the car

SMALL = 0.05  # metres: lower letters get few steps to a bend, or those of four tyres weigh more than the car's body
STEP = 0.004  # metres to each side, to tell how steep a surface is


def flat_piece(layer, folder):
    """One layer as a mesh: x to the reader's right, y up, z out of the car."""
    if "word" in layer:
        curve = bpy.data.curves.new("sign", "FONT")
        curve.body, curve.align_x, curve.align_y = layer["word"], "CENTER", "CENTER"
        if "font" in layer:
            curve.font = bpy.data.fonts.load(os.path.join(folder, layer["font"]))
    else:
        curve = bpy.data.curves.new("sign", "CURVE")
        curve.dimensions, curve.fill_mode = "2D", "BOTH"
        for line in layer["lines"]:
            line = rounded(line, layer["round"], layer["round"] / 2) if layer.get("round") else np.array(line, float)
            spline = curve.splines.new("POLY")
            spline.points.add(len(line) - 1)
            spline.points.foreach_set("co", np.column_stack([line, np.zeros(len(line)), np.ones(len(line))]).ravel())
            spline.use_cyclic_u = True
    low, high = layer.get("low", 0.0), layer["high"]
    edge = min(layer.get("edge", 0.0004), (high - low) / 3)
    curve.bevel_resolution = 0 if edge < 0.001 else 2  # nobody sees how round an edge of less than a millimetre is
    if "word" not in layer:
        curve.extrude, curve.bevel_depth, curve.offset = (high - low) / 2 - edge, edge, layer.get("grow", 0.0) - edge
    thing = bpy.data.objects.new("sign", curve)
    bpy.context.scene.collection.objects.link(thing)
    if "word" in layer:  # made to its size first, so that thickness and edges stay as asked
        bpy.context.view_layer.update()
        corners = np.array([v.co for v in thing.to_mesh().vertices])
        size = np.ptp(corners, 0)
        thing.to_mesh_clear()
        curve.size *= layer["tall"] / size[1]
        curve.resolution_u = 2 if layer["tall"] < SMALL else 6
        across = layer["wide"] / (size[0] * layer["tall"] / size[1])
        curve.extrude, curve.bevel_depth, curve.offset = (high - low) / 2 - edge, edge, layer.get("grow", 0.0) - edge
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(thing)
    if "word" in layer:
        places = np.array([v.co for v in mesh.vertices])
        middle = (places.min(0) + places.max(0))[:2] / 2
        mesh.transform(Matrix.Translation((*layer.get("middle", (0, 0)), 0)) @ Matrix.Diagonal((across, 1, 1, 1)) @ Matrix.Translation((*-middle, 0)))
    mesh.transform(Matrix.Translation((0, 0, (low + high) / 2)))
    mesh.materials.clear()
    mesh.materials.append(MATERIALS[layer["stuff"]])
    return mesh


def pressed_letters(car, where):
    """Letters pressed into the metal itself have to be known while it is built. For each its outlines on the panel `where`, the outer one first; none without a folder of signs."""
    folder = dict(word.split("=", 1) for word in sys.argv if "=" in word).get("signs")
    path = os.path.join(folder, car + "_pressed.json") if folder else ""
    if not os.path.exists(path):
        return []
    with open(path) as file:
        return [[np.array(line, float) for line in letter] for letter in json.load(file).get(where, [])]


def carriers(on):
    return [thing for thing in bpy.context.scene.objects if thing.name.startswith(on) and not thing.name.startswith("sign")]


def distance(things, start, way):  # how far it is from `start` to the first of them
    first = np.inf
    for thing in things:
        back = thing.matrix_world.inverted()
        hit, place, _, _ = thing.ray_cast(back @ Vector(start), (back.to_3x3() @ Vector(way)).normalized())
        if hit:
            first = min(first, (thing.matrix_world @ place - Vector(start)).length)
    return first


def stands(sign, side, half):
    """Where its middle is and which way it lies: like a stiff plate laid against the car there, so that it touches but does not dip in."""
    right, out = (np.array(way, float) for way in TOWARDS[side])
    a, b = sign["at"]
    middle = (right * a if side in ("ahead", "behind") else np.array([0, a, 0])) + (0, 0, b) + out * 9
    things = carriers(sign.get("on", ""))
    steps = np.array([(x, y) for x in np.linspace(-1, 1, 9) for y in np.linspace(-1, 1, 5)]) * half
    far = np.array([distance(things, middle + x * right + (0, 0, y), -out) for x, y in steps])
    there = np.isfinite(far)
    if there.sum() < 6:
        raise ValueError(f"nothing carries the sign at {sign['at']} seen from {side}")
    lean = np.linalg.lstsq(np.column_stack([steps[there], np.ones(there.sum())]), -far[there], rcond=None)[0]
    if sign.get("upright"):
        lean[:2] = 0
    touch = (-far[there] - steps[there] @ lean[:2]).max() if not sign.get("sinks") else lean[2]
    x, y = right + out * lean[0], np.array([0, 0, 1.0]) + out * lean[1]
    x /= np.linalg.norm(x)
    z = np.cross(x, y)
    z /= np.linalg.norm(z)
    place = np.eye(4)
    place[:3, 0], place[:3, 1], place[:3, 2], place[:3, 3] = x, np.cross(z, x), z, middle + out * (touch + sign.get("off", 0.0))
    return Matrix(place.tolist())


def cut_small(piece):
    """So that no edge of its face is longer than two steps: a long one would dip into a surface that swells out."""
    soup = bmesh.new()
    soup.from_mesh(piece)
    top = max(v.co.z for v in soup.verts)
    bmesh.ops.delete(soup, geom=[face for face in soup.faces if face.normal.z < -0.9], context="FACES")  # nobody sees it from behind
    for _ in range(6):
        long = [edge for edge in soup.edges if edge.calc_length() > 2 * STEP and min(v.co.z for v in edge.verts) > top - 1e-6]
        if not long:
            break
        bmesh.ops.subdivide_edges(soup, edges=long, cuts=1)
        bmesh.ops.triangulate(soup, faces=[face for face in soup.faces if len(face.verts) > 3])
    soup.to_mesh(piece)
    soup.free()


def laid_on(piece, sign, side, things):
    """A copy of a flat piece, bent round the sign's middle if it is to run round that, and laid on `things` point by point."""
    right, out = (np.array(way, float) for way in TOWARDS[side])
    radius, angle = sign.get("around", (0, 0))
    a, b = sign["at"]
    middle = (right * a if side in ("ahead", "behind") else np.array([0, a, 0])) + (0, 0, b) + out * 9
    piece = piece.copy()
    if sign.get("follows"):
        cut_small(piece)
    faces = [p.index for p in piece.polygons if p.normal.z > 0.9]
    known, looks = {}, {}
    keys = [(round(v.co.x, 5), round(v.co.y, 5)) for v in piece.vertices]
    for v, key in zip(piece.vertices, keys):
        x, y, z = v.co
        if key not in known:
            turn, far = np.radians(angle) + x / radius if radius else 0, radius + y
            start = middle + far * (np.sin(turn) * right + np.array([0, 0, np.cos(turn)])) + (0 if radius else x) * right
            known[key] = start - out * distance(things, start, -out)
            if not np.isfinite(known[key]).all():
                raise ValueError(f"nothing carries all of the sign at {sign['at']} seen from {side}")
            if sign.get("follows"):  # a mirror shows every flat bit it is made of, so it looks as the surface does on the whole there
                up = np.array([0, 0, 1.0])
                steep = [(distance(things, start - STEP * way, -out) - distance(things, start + STEP * way, -out)) / (2 * STEP) for way in (right, up)]
                looks[key] = out - sum(np.nan_to_num(k, posinf=0, neginf=0) * way for k, way in zip(steep, (right, up)))
        v.co = Vector(known[key] + out * (z + sign.get("off", 0.0)))
    if side == "right":
        piece.flip_normals()
    if looks:
        wanted = [(0, 0, 0)] * len(piece.loops)  # that is: as it is
        for face in faces:
            piece.polygons[face].use_smooth = True
            for loop in piece.polygons[face].loop_indices:
                wanted[loop] = Vector(looks[keys[piece.loops[loop].vertex_index]]).normalized()
        piece.normals_split_custom_set(wanted)
    return piece


def put_on(car, folder):
    """All signs of `car`, the last thing to be built: they lie on what is there already."""
    path = os.path.join(folder, car + ".json")
    if not os.path.exists(path):
        print("no signs for", car, "in", folder)
        return
    with open(path) as file:
        wanted = json.load(file)
    for name in wanted.get("instead", []):
        for thing in [thing for thing in bpy.context.scene.objects if thing.name.split(".")[0] == name]:
            bpy.data.objects.remove(thing)
    bpy.context.view_layer.update()
    for sign in wanted["signs"]:
        layers = sign["shape"]
        if isinstance(layers, str):
            with open(os.path.join(folder, layers)) as file:
                layers = json.load(file)
        pieces = [flat_piece(layer, folder) for layer in layers]
        places = np.array([v.co for piece in pieces for v in piece.vertices])
        half = np.abs(places[:, :2]).max(0)
        for side in ("left", "right") if sign["from"] == "both" else (sign["from"],):
            if "around" in sign or sign.get("follows"):
                things = carriers(sign["on"])
                laid = [laid_on(piece, sign, side, things) for piece in pieces]
            else:
                lies = stands(sign, side, half)
                laid = [piece.copy() for piece in pieces]
                for piece in laid:
                    piece.transform(lies)
            for piece in laid:
                thing = bpy.data.objects.new("sign", piece)
                bpy.context.scene.collection.objects.link(thing)
