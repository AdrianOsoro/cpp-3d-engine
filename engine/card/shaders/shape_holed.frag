#version 450
// As shape.frag, for shapes in which their picture cuts holes. Both sides of them are seen. shape_cut.frag has cut the holes: only what lies at the
// depth that it left is drawn, so nothing has to be thrown away here, and the card can ask before it works out the light.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define BOTH_SIDES
#include "shape_colour.glsl"

layout(location = 0) out vec4 colour;

void main() {
    colour = colour_of_shape();
}
