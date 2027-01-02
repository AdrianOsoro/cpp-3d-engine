#version 450
// What is a hole for the eye is one for the light too. And of light that meets what is half there, half goes on: every other point of the map.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
layout(set = 2, binding = 0) uniform sampler2DArray pictures;
#include "holes.glsl"

layout(location = 0) in vec2 on_image;
layout(location = 1) in float others;
layout(location = 2) flat in vec2 cut;

void main() {
    const vec3 at = vec3(on_image, 0.0);
    const float there = cut.y > 0.0 ? texture(pictures, at).a * others : covered_part(pictures, at, cut.x, others);
    if (there <= limit_of(gl_FragCoord.xy)) {
        discard;
    }
}
