#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "light.glsl"

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    const vec2 place = at - frame.shift.xy;
    const vec3 direction = frame.forward.xyz + frame.right.xyz * (place.x * frame.right.w) + frame.up.xyz * (place.y * frame.up.w);
    colour = vec4(sky(normalize(direction).y), 1.0);
}
