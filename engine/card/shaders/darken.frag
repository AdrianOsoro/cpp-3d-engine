#version 450
// Takes away from the light what things near a point keep from it, see occlusion.frag. Sunlight and lamps are left alone.
#extension GL_GOOGLE_include_directive : require
#include "around.glsl"
#include "thrown_back.glsl"

layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 2, binding = 1) uniform sampler2D depth;
layout(set = 2, binding = 2) uniform sampler2D open;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    const ivec2 pixel = ivec2(gl_FragCoord.xy), last = textureSize(light, 0) - 1;
    colour = texelFetch(light, pixel, 0);
    const vec2 note = note_from(colour.a);
    colour.a = 1.0;
    if (note.x <= 0.0) {
        return;
    }
    // The mean of the pixels round it on the same face: each of them looked along other lines.
    const float here = texelFetch(depth, pixel, 0).r;
    float sum = 0.0, weights = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const ivec2 p = clamp(pixel + ivec2(x, y), ivec2(0), last);
            const float weight = max(1.0 - abs(texelFetch(depth, p, 0).r / here - 1.0) * 40.0, 0.0);
            sum += texelFetch(open, p, 0).r * weight;
            weights += weight;
        }
    }
    // Cells beside a face of the land are known exactly (corners.glsl); what is hidden twice is not darkened twice. The colour of what hides is
    // not known here, so it counts as grey.
    const vec3 grey = vec3(0.4);
    const float before = with_light_thrown_back(note.y, grey).x, now = with_light_thrown_back(min(sum / max(weights, 1e-4), note.y), grey).x;
    colour.rgb *= 1.0 - note.x * (1.0 - now / max(before, 1e-4));
}
