#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "sky.glsl"
#include "clouds.glsl"
#define SHADOW_BLOCKS_AT 9
#include "shadow.glsl"
#define MIRROR_AT 6
#include "mirror.glsl"
#include "water.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec3 outward;
layout(location = 2) flat in uint kind;
layout(location = 0) out vec4 colour;

void main() {
    colour = water_at(waters[min(kind, uint(kMostWaters - 1))], from_eye, outward);
}
