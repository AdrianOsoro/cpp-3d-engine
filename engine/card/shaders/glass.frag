#version 450
// What tints what lies behind it.
#extension GL_GOOGLE_include_directive : require
#define PANE
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "glass.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) flat in uint side;
layout(location = 4) flat in vec2 look;  // how rough, how much metal
layout(location = 0) out vec4 colour;

void main() {
    if (material.a >= 2.0) {  // it glows
        colour = vec4(hazy(material.rgb * frame.sun_light.w, from_eye), material.a - 2.0);
        return;
    }
    const vec3 normal = outward_of(side);
    const vec4 at_once = mirrored_by_pane(look, normal, from_eye);
    const float hidden = hidden_by_pane(1.0 - material.a, look, at_once);
    colour = through_pane(light_from(material.rgb, look, at_once, normal, normal, from_eye, 1.0, false, vec3(0.0)), hidden, from_eye);
}
