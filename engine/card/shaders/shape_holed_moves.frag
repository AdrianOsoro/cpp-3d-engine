#version 450
// As shape_holed.frag, for things that say who they are.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define BOTH_SIDES
#include "shape_colour.glsl"
#include "cut_shape.glsl"
#include "moved.glsl"

layout(location = 0) out vec4 colour;

void main() {
    cut_holes();
    colour = colour_of_shape();
    moved = way_back(from_eye);
}
