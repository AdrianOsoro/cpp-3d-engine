#version 450
// As shape_glass.frag, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#define BOTH_SIDES
#define PANE
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "shape_colour.glsl"
#include "mapped_colour.glsl"

layout(location = 0) out vec4 colour;

void main() { colour = colour_of_mapped_glass(); }
