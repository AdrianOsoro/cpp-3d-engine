#version 450
// The sides of models, which may face anywhere. For the solid pass the last number does not matter: nothing is mixed there.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "light.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) in vec3 normal;
layout(location = 3) flat in vec2 look;
layout(location = 0) out vec4 colour;

void main() {
    const bool glows = material.a >= 2.0;
    colour = vec4(glows ? hazy(material.rgb * frame.sun_light.w, from_eye) : hazy(light_from(material.rgb, look, normalize(normal), normalize(normal), from_eye, 1.0, true, vec3(0.0)), from_eye), glows ? material.a - 2.0 : material.a);
    if (material.a == 1.0 || material.a == 3.0) {  // solid: nothing is mixed, so this number is free
        colour.a = note_beside(colour.rgb, from_eye);
    }
}
