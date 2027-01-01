#version 450
// As shape_cut.frag, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
layout(set = 2, binding = 8) uniform sampler2DArray pictures;
layout(location = 4) in vec2 on_image;
layout(location = 8) flat in vec4 over;
layout(location = 11) flat in vec4 more;
layout(location = 12) in vec4 tint;
#include "cut_shape.glsl"

layout(location = 0) out vec4 colour;

void main() {
    cut_holes();
    colour = vec4(0.0);  // it is not written
}
