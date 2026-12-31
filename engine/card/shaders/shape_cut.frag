#version 450
// Only how near a shape with holes is, before shape_holed.frag gives it its colour: leaves lie many deep, and what others hide is then never lit.
#extension GL_GOOGLE_include_directive : require
layout(set = 2, binding = 8) uniform sampler2DArray pictures;
layout(location = 4) in vec2 on_image;
layout(location = 5) flat in uint layer;
layout(location = 8) flat in vec4 over;
#include "cut_shape.glsl"

layout(location = 0) out vec4 colour;

void main() {
    cut_holes();
    colour = vec4(0.0);  // it is not written
}
