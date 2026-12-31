"""Clothes over skin and over each other: what lies under another piece is tucked below it and moves as that does, and what nobody can see is cut away."""
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform, intersect_point_line

UNDER = 0.008    # metres that a covered piece keeps below the one above it
THICK = 0.045    # so far above the skin a piece may hang and still cover it
POKES = 0.030    # and so far something may stick out through it
KEEPS = 2        # rows of faces that stay under an edge, for when somebody bends


def weights_at(face, place, layer, names):
    """How much each bone moves this place of a triangle."""
    a, b, c = (vertex.co for vertex in face.verts)
    shares = barycentric_transform(place, a, b, c, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
    out = {}
    for vertex, share in zip(face.verts, shares):
        for group, weight in vertex[layer].items():
            out[names[group]] = out.get(names[group], 0) + weight * max(share, 0)
    return out


def cover_of(vertex, tree, shell):
    """The place over it, which way is out there, on which face, and how far the vertex sticks out through it. Nothing if it lies bare."""
    at, up = vertex.co, vertex.normal
    near, normal, face, _ = tree.find_nearest(at, POKES)
    if near is not None:
        out = normal if normal.dot(up) >= 0 else -normal  # a hem has an inner side too
        ends = any(edge.is_boundary and (intersect_point_line(near, edge.verts[0].co, edge.verts[1].co)[0] - near).length < 1e-4 for edge in shell.faces[face].edges)
        if not ends and abs(normal.dot(up)) > 0.1:
            return near, out, face, (at - near).dot(out)
    over, normal, face, far = tree.ray_cast(at - up * 0.001, up, THICK)
    if over is not None and abs(normal.dot(up)) >= 0.3:
        return over, up, face, -far
    return None, None, None, None


def pieces_of(mesh):
    """Its faces, sorted by what hangs together."""
    rest = set(mesh.faces)
    while rest:
        piece, front = [], [rest.pop()]
        while front:
            face = front.pop()
            piece.append(face)
            for beside in {other for edge in face.edges for other in edge.link_faces} & rest:
                rest.remove(beside)
                front.append(beside)
        yield piece


def tuck(inner, outer, bones):
    """Both are meshes at rest, in the same place. Returns how many faces went."""
    shell, below = bmesh.new(), bmesh.new()
    shell.from_mesh(outer.data)
    bmesh.ops.triangulate(shell, faces=shell.faces)
    shell.faces.ensure_lookup_table()
    tree = BVHTree.FromBMesh(shell)
    outer_names, inner_groups = [group.name for group in outer.vertex_groups], {group.name: group.index for group in inner.vertex_groups}
    below.from_mesh(inner.data)
    below.normal_update()
    above_layer, layer = shell.verts.layers.deform.verify(), below.verts.layers.deform.verify()
    hidden = set()
    for vertex in below.verts:
        over, out, face, sticks_out = cover_of(vertex, tree, shell)
        if over is None:
            continue
        hidden.add(vertex)
        if sticks_out > -UNDER:
            vertex.co = over - out * UNDER
        # The same bones as what lies over it, or the two would cross as soon as somebody moves.
        for bone in bones & inner_groups.keys():
            if inner_groups[bone] in vertex[layer]:
                del vertex[layer][inner_groups[bone]]
        for bone, weight in weights_at(shell.faces[face], over, above_layer, outer_names).items():
            if bone in bones and weight > 0:
                if bone not in inner_groups:
                    inner_groups[bone] = inner.vertex_groups.new(name=bone).index
                vertex[layer][inner_groups[bone]] = weight
    deep = hidden
    for _ in range(KEEPS):
        deep = {vertex for vertex in deep if all(edge.other_vert(vertex) in deep for edge in vertex.link_edges)}
    gone = [face for face in below.faces if all(vertex in deep for vertex in face.verts)]
    bmesh.ops.delete(below, geom=gone, context="FACES")
    left_over = []  # strips that this has cut off, such as a waistband
    for piece in pieces_of(below) if gone else ():
        corners = [vertex in hidden for face in piece for vertex in face.verts]
        left_over += piece if sum(corners) > 0.6 * len(corners) else []
    bmesh.ops.delete(below, geom=left_over, context="FACES")
    below.to_mesh(inner.data)
    shell.free()
    below.free()
    return len(gone) + len(left_over)


def tuck_all(pieces, bones):
    """`pieces`: from the outermost to the skin. `bones`: their names."""
    return sum(tuck(inner, outer, bones) for i, inner in enumerate(pieces) for outer in pieces[:i])
