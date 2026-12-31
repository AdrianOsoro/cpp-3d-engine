#version 450
// As shape.frag, for shapes in which their picture cuts holes. Both sides of them are seen.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define BOTH_SIDES
#include "shape_colour.glsl"
#include "cut_shape.glsl"

layout(location = 0) out vec4 colour;

void main() {
    cut_holes();
    colour = colour_of_shape();
}
