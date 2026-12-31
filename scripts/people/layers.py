"""Clothes over skin and over each other: what lies under another piece is tucked below it, and what nobody can see is cut away."""
import bmesh
from mathutils.bvhtree import BVHTree

UNDER = 0.005    # metres that a covered piece keeps below the one above it
THICK = 0.045    # so far above the skin a piece may hang and still cover it
POKES = 0.025    # and so far something may stick out through it
KEEPS = 3        # rows of faces that stay under an edge, for when somebody bends


def tuck(inner, outer):
    """Both are meshes at rest, in the same place. Returns how many faces went."""
    shell, below = bmesh.new(), bmesh.new()
    shell.from_mesh(outer.data)
    tree = BVHTree.FromBMesh(shell)
    below.from_mesh(inner.data)
    below.normal_update()
    hidden = set()
    for vertex in below.verts:
        at, out = vertex.co, vertex.normal
        over, normal, _, far = tree.ray_cast(at - out * 0.001, out, THICK)
        if over is None:
            over, normal, _, _ = tree.ray_cast(at, -out, POKES)
            far = -1.0
            if over is None or normal.dot(out) < 0.3:
                continue
        elif abs(normal.dot(out)) < 0.3:
            continue
        hidden.add(vertex)
        if far < UNDER:
            vertex.co = over - out * UNDER
    deep = hidden
    for _ in range(KEEPS):
        deep = {vertex for vertex in deep if all(edge.other_vert(vertex) in deep for edge in vertex.link_edges)}
    gone = [face for face in below.faces if all(vertex in deep for vertex in face.verts)]
    bmesh.ops.delete(below, geom=gone, context="FACES")
    below.to_mesh(inner.data)
    shell.free()
    below.free()
    return len(gone)


def tuck_all(pieces):
    """From the outermost to the skin."""
    return sum(tuck(inner, outer) for i, inner in enumerate(pieces) for outer in pieces[:i])
