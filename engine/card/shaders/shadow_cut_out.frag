#version 450
// Leaves and bars let light through the same holes that one sees in them, see cut_out.frag.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "cubes.glsl"

layout(location = 0) in vec3 from_middle;
layout(location = 1) flat in uint side;

void main() {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    if ((mix_up(cube_at(from_middle, outward, 8)) & 3u) == 0u) {
        discard;
    }
}
