#version 450
// The sides of models that light passes through.
#extension GL_GOOGLE_include_directive : require
#define PANE
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "glass.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) in vec3 normal;
layout(location = 3) flat in vec2 look;
layout(location = 0) out vec4 colour;

void main() {
    if (material.a >= 2.0) {  // it glows
        colour = vec4(hazy(material.rgb * frame.sun_light.w, from_eye), material.a - 2.0);
        return;
    }
    const vec3 upright = normalize(normal);
    const vec4 at_once = mirrored_by_pane(look, upright, from_eye);
    const float hidden = hidden_by_pane(1.0 - material.a, look, at_once);
    colour = through_pane(light_from(material.rgb, look, at_once, upright, upright, from_eye, 1.0, true, vec3(0.0)), hidden, from_eye);
}
