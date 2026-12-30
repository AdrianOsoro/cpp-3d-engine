#version 450
// A flat square that faces the eye, on which puff.frag paints a ball of smoke; or a strip for a spark.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "puff.glsl"
#define SHADOWS_FOR_CORNERS
#include "shadow.glsl"

layout(set = 0, binding = 2) readonly buffer Puffs { Puff puffs[]; };
layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 2) uniform Hows { vec4 how; };  // x: 1 if puff.frag can see how deep the scene is
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) out vec2 on_disc;  // -1 to 1
layout(location = 2) flat out uint number;
layout(location = 3) out float sunny;  // smoke has no sharp shadows, so to ask at four places is enough, and asking for each pixel took two thirds of the time

void main() {
    const Puff puff = puffs[gl_InstanceIndex];
    const uint i = gl_VertexIndex < 3 ? gl_VertexIndex : gl_VertexIndex == 3 ? 2u : gl_VertexIndex == 4 ? 1u : 3u;
    on_disc = vec2(float(i & 1u), float(i >> 1)) * 2.0 - 1.0;
    number = gl_InstanceIndex;
    vec3 middle = puff.place.xyz, right, up;
    const float size = puff.place.w;
    if (puff.streak.xyz != vec3(0.0)) {
        up = puff.streak.xyz;
        right = cross(up, middle);
        // Never thinner than a pixel or so, or it would flicker; puff.frag makes it fainter by as much.
        right *= max(size, how.y * length(middle)) / max(length(right), 1e-6);
    } else {
        puff_axes(middle, right, up);
        right *= size;
        up *= size;
        if (how.x == 0.0) {  // then the card compares depths, and would cut it in half where it stands on the ground: so its front counts
            const float whole = length(middle), nearer = max(whole - 0.7 * size, 0.1 * whole) / whole;
            middle *= nearer, right *= nearer, up *= nearer;
        }
    }
    sunny = puff.streak.xyz != vec3(0.0) ? 1.0 : sun_arrives(puff.place.xyz + 0.6 * size * (normalize(right) * on_disc.x + normalize(up) * on_disc.y), frame.to_sun.xyz, frame.to_sun.xyz, true);
    from_eye = middle + right * on_disc.x + up * on_disc.y;
    gl_Position = on_picture(from_eye);
}
