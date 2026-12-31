#version 450
// What is a hole for the eye is one for the light too.
#extension GL_GOOGLE_include_directive : require
layout(set = 2, binding = 0) uniform sampler2DArray pictures;
#include "holes.glsl"

layout(location = 0) in vec2 on_image;
layout(location = 1) flat in uint layer;
layout(location = 2) flat in float cut;

void main() {
    if (covered_part(pictures, vec3(on_image, layer), cut) <= limit_of(gl_FragCoord.xy)) {
        discard;
    }
}
