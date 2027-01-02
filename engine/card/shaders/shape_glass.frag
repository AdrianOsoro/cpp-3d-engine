#version 450
// Shapes that light passes through. What they mirror stays as bright as on anything else, however clear they are.
#extension GL_GOOGLE_include_directive : require
#define PANE
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "shape_colour.glsl"

layout(location = 0) out vec4 colour;

void main() { colour = colour_of_glass(); }
