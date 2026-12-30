#version 450
// Shapes of triangles.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "shape_colour.glsl"

layout(location = 0) out vec4 colour;

void main() { colour = colour_of_shape(); }
