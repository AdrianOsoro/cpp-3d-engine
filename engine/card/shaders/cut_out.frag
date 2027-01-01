#version 450
// Leaves and bars: they let a quarter of the light through, in small squares that stay at their place in the world.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "light.glsl"
#include "corners.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) flat in uint side;
layout(location = 2, component = 1) flat in uint cells;
layout(location = 3) centroid in vec3 in_cells;
layout(location = 4) flat in vec2 look;  // how rough, how much metal
layout(location = 0) out vec4 colour;

void main() {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    if ((mix_up(cube_at(from_eye, outward, 8)) & 3u) == 0u) {
        discard;
    }
    colour = vec4(material.a >= 2.0 ? hazy(material.rgb * frame.sun_light.w, from_eye) : lit(material.rgb, look, side, from_eye, open_to_sky(cells, side, in_cells)), 0.0);
    colour.a = note_beside(colour.rgb, from_eye);
}
