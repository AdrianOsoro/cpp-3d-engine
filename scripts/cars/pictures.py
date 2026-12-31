"""Materials with a picture on them, for what is too fine to build: the ribs and prisms behind a lamp's glass, the shades of its bulbs and reflectors.
The pictures are worked out here, none is a photograph."""
import bpy
import numpy as np

from panels import MATERIALS, material


def pictured(name, colours, rough, coat=0.0, metal=0.0):
    """`colours`: rows from below, of linear light."""
    high, wide = colours.shape[:2]
    light = np.clip(colours, 0, 1)
    shown = np.where(light < 0.0031308, light * 12.92, 1.055 * light ** (1 / 2.4) - 0.055)
    image = bpy.data.images.new(name, wide, high)
    image.pixels.foreach_set(np.concatenate([shown, np.ones((high, wide, 1))], 2).astype(np.float32).ravel())
    image.pack()
    material(name, (1, 1, 1), metal, rough, coat=coat)
    tree = MATERIALS[name].node_tree
    shader, picture = next(n for n in tree.nodes if n.type == "BSDF_PRINCIPLED"), tree.nodes.new("ShaderNodeTexImage")
    picture.image = image
    tree.links.new(picture.outputs["Color"], shader.inputs["Base Color"])


def sheet(size, dots):
    """An empty picture of `size` metres, `dots` to the metre, and where each dot is."""
    wide, high = (round(s * dots) for s in size)
    x, y = np.meshgrid((np.arange(wide) + 0.5) / dots, (np.arange(high) + 0.5) / dots)
    return np.zeros((high, wide, 3)), x, y


def step(at, edge, soft):  # from 0 before `edge` to 1 behind it
    t = np.clip((at - edge) / soft + 0.5, 0, 1)
    return t * t * (3 - 2 * t)


def field(x, y, low, high, soft):  # 1 within a rectangle, with soft edges
    return step(x, low[0], soft) * step(-x, -high[0], soft) * step(y, low[1], soft) * step(-y, -high[1], soft)


def lay(colours, part, colour):  # `colour` over what is there, as far as `part` says
    colours += (np.asarray(colour) - colours) * part[..., None]
