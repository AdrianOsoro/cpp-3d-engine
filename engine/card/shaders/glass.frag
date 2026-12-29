#version 450
// What tints what lies behind it.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define HAS_SHADOWS
#include "shadow.glsl"
#include "light.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) flat in uint side;
layout(location = 0) out vec4 colour;

void main() {
    const bool glows = material.a >= 2.0;
    colour = vec4(lit(material.rgb, glows, side, from_eye), glows ? material.a - 2.0 : material.a);
}
