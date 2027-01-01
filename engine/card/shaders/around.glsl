// What a solid surface notes beside its colour, in the fourth number of the light, for darken.frag: how much of its light came from all around,
// for only that can be kept away by what stands near, and how much of it corners.glsl has kept away already. 0: nothing to darken.
// The light from around seldom has the colour of the rest: in the sun it is the bluer part. So it also says by how much more of the red than of the
// blue came from around; green lies between. Three shares do not fit beside the corners, so a surface in green light from a lamp is darkened a little wrong.
// That number has 16 bits. Three whole numbers are laid into them so that they come back exactly; the smallest and the largest patterns of each sign
// are left out, because a card may treat those as it likes.
// These are few steps. Which of two a pixel takes is chance, so that their mean is right and no edge of a step shows.
#include "grain.glsl"
const uint kFirstPattern = 0x400u, kPatterns = 0x7800u;  // of each sign
const float kShares = 48.0, kLeans = 7.0, kCorners = 79.0;  // steps: of the share, of the lean to each side, and of the corners
float all_of(vec3 light) { return light.r + light.g + light.b; }  // each colour counts the same, or little would be known of the blue, which is most of a shade

float note_of(vec3 light, vec3 around, float corners) {
    const float part = all_of(around) / max(all_of(light), 1e-6), share = floor(clamp(part, 0.0, 1.0) * kShares + grain(gl_FragCoord.yx + 5.0));
    if (share < 1.0) {
        return 0.0;
    }
    const float kLittle = 1e-5;  // a colour that is not there at all leans to neither side
    const vec2 parts = clamp((around.rb + kLittle * part) / (light.rb + kLittle), 0.0, 1.0);
    const float lean = floor((parts.x - parts.y) / max(parts.x + parts.y, 1e-6) * kLeans + kLeans + grain(gl_FragCoord.xy));
    const uint all = (uint(share - 1.0) * uint(2.0 * kLeans + 1.0) + uint(lean)) * uint(kCorners + 1.0) + uint(round(clamp(corners, 0.0, 1.0) * kCorners));
    return unpackHalf2x16(all < kPatterns ? kFirstPattern + all : 0x8000u + kFirstPattern + all - kPatterns).x;
}

// Returns how much of each colour of `light` came from around.
vec3 note_from(float note, vec3 light, out float corners) {
    const uint pattern = packHalf2x16(vec2(note, 0.0)) & 0xffffu, size = pattern & 0x7fffu;
    corners = 1.0;
    if (size < kFirstPattern) {
        return vec3(0.0);
    }
    const uint all = size - kFirstPattern + (pattern >= 0x8000u ? kPatterns : 0u), each = uint(kCorners + 1.0), leans = uint(2.0 * kLeans + 1.0);
    corners = float(all % each) / kCorners;
    const float share = float(all / each / leans + 1u) / kShares, lean = (float(all / each % leans) - kLeans) / kLeans;
    const vec3 way = vec3(1.0 + lean, 1.0, 1.0 - lean);
    return min(way * (share * all_of(light) / max(dot(light, way), 1e-6)), 1.0);
}
