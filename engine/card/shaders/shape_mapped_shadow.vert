#version 450
// As shape_shadow.vert, for materials that have SurfaceMaps and are not everywhere.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#include "common.glsl"
#include "shape.glsl"
#include "mapped_corner.glsl"
#include "onto_map.glsl"

layout(location = 0) out vec2 on_image;
layout(location = 1) out float others;
layout(location = 2) flat out vec2 cut;  // and whether it is mixed

void main() {
    const ShapeCorner corner = opened(corners[gl_VertexIndex]);
    const ShapeThing thing = things[first.x + gl_InstanceIndex];
    const vec4 there = all_maps[thing.made.x].there;
    on_image = place_on(kOnColour, thing.made.x, corner.texture_at, second_place());
    others = there.x * own_colour().a;
    cut = there.yz;
    gl_Position = onto_map(place_in(thing, corner.at) + shift.xyz);
}
