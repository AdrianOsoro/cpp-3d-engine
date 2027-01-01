#version 450
// Takes away from the light what things near a point keep from it, see occlusion.frag. Sunlight, lamps, what glows and the air before it are left alone.
#extension GL_GOOGLE_include_directive : require
#include "around.glsl"
#include "thrown_back.glsl"

layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 2, binding = 1) uniform sampler2D depth;
layout(set = 2, binding = 2) uniform sampler2D open;
layout(set = 2, binding = 3) uniform sampler2D half_wide;  // depths, as many as `open` has
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    const ivec2 pixel = ivec2(gl_FragCoord.xy);
    colour = texelFetch(light, pixel, 0);
    float corners;
    const vec3 around = note_from(colour.a, colour.rgb, corners);
    colour.a = 1.0;
    if (around == vec3(0.0)) {
        return;
    }
    // The mean of those round it on the same face: each of them looked along other lines. They are half as many each way.
    const float here = texelFetch(depth, pixel, 0).r;
    const ivec2 first = (pixel + 1) / 2 - 2, most = textureSize(open, 0) - 1;
    float sum = 0.0, weights = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const ivec2 p = clamp(first + ivec2(x, y), ivec2(0), most);
            const float weight = max(1.0 - abs(texelFetch(half_wide, p, 0).r / here - 1.0) * 40.0, 0.0);
            sum += texelFetch(open, p, 0).r * weight;
            weights += weight;
        }
    }
    const float is_open = weights > 0.0 ? sum / weights : 1.0;  // something too thin for the smaller picture stays as it was
    // Cells beside a face of the land are known exactly (corners.glsl); what is hidden twice is not darkened twice. The colour of what hides is
    // not known here, so it counts as grey.
    const vec3 grey = vec3(0.4);
    const float before = with_light_thrown_back(corners, grey).x, now = with_light_thrown_back(min(is_open, corners), grey).x;
    colour.rgb *= 1.0 - around * (1.0 - now / max(before, 1e-4));
}
