#version 450
// As shape_shadow.vert, for shapes in which their picture cuts holes.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"
#include "onto_map.glsl"

layout(location = 0) out vec2 on_image;
layout(location = 1) flat out uint layer;
layout(location = 2) flat out float cut;

void main() {
    const ShapeCorner corner = opened(corners[gl_VertexIndex]);
    const ShapeThing thing = things[first.x + gl_InstanceIndex];
    on_image = corner.texture_at;
    layer = first.y;
    cut = surfaces[thing.made.x].over.w;
    gl_Position = onto_map(place_in(thing, corner.at) + shift.xyz);
}
