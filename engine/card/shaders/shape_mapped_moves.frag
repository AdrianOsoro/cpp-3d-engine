#version 450
// As shape_moves.frag, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#define BOTH_SIDES
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "shape_colour.glsl"
#include "mapped_colour.glsl"
#include "moved.glsl"

layout(location = 0) out vec4 colour;

void main() {
    colour = colour_of_mapped();
    moved = way_back(from_eye);
}
