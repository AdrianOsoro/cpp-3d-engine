#version 450
// What hides everything behind it.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define LAMPS_AT 10
#include "light.glsl"
#include "corners.glsl"
#include "pattern.glsl"

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 material;
layout(location = 2) flat in uint side;
layout(location = 2, component = 1) flat in uint cells;
layout(location = 3) centroid in vec3 in_cells;
layout(location = 4) flat in vec2 look;  // how rough, how much metal
layout(location = 4, component = 2) flat in float pattern;
layout(location = 0) out vec4 colour;

void main() {
    const vec3 at = on_the_land(from_eye), right = dFdx(at), down = dFdy(at);
    const Patterned own = with_pattern(material.rgb, look.x, pattern, side, at, right, down);
    colour = vec4(material.a >= 2.0 ? hazy(material.rgb * frame.sun_light.w, from_eye) : lit(own.colour, vec2(own.rough, look.y), own.normal, side, from_eye, open_to_sky(cells, side, in_cells), pattern == 0.0), 0.0);
    colour.a = note_beside(colour.rgb, from_eye);
}
