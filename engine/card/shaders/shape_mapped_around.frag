#version 450
// As shape_around.frag, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define TAKES_SURROUNDINGS
#include "shape_colour.glsl"
#include "mapped_colour.glsl"

layout(location = 0) out vec4 colour;

void main() { colour = vec4(colour_of_mapped().rgb, 1.0); }
