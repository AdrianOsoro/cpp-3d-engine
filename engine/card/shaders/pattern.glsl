// The fine pattern of a material, such as the grain of asphalt: see Painter::use_patterns(). It makes the colour lighter and darker, and
// from far away, where the card reads the smaller pictures, it leaves it as it is. Needs `frame`.
#include "relief.glsl"
layout(set = 2, binding = 8) uniform sampler2DArray patterns;  // half the light on average; the card has turned them into light already
layout(set = 2, binding = 9) uniform sampler2DArray pattern_reliefs;

const float kPatternMetres = 4.0;  // as in view/texture.hpp
// The same picture once more, so many times larger and very soft. Or one would see that it comes again every four metres.
const float kLarger = 7.0;
const float kSofter = 8.0;
const float kOfLarger = 0.6;  // how much that one counts, times the fourth number of the pattern

// Where a point on the land is, counted from a place that stays where it is. The two pictures fit together again every 28 metres.
vec3 on_the_land(vec3 from_eye) {
    const vec3 whole = vec3(frame.eye_metres.xyz);
    const float again = kPatternMetres * kLarger;
    return vec3(frame.eye_metres.xyz - ivec3(floor(whole / again)) * int(again)) + frame.eye_rest.xyz + from_eye;
}

struct Patterned {
    vec3 colour, normal;
    float rough;
};
// `at`: metres. `right`, `down`: how far it is from there to the next pixels; worked out by the caller, outside of any if.
Patterned with_pattern(vec3 colour, float rough, float pattern, uint side, vec3 at, vec3 right, vec3 down) {
    Patterned made = Patterned(colour, outward_of(side), rough);
    if (pattern == 0.0) {
        return made;
    }
    const uint axis = side >> 1;
    const vec2 place = (axis == 0u ? at.zy : axis == 1u ? at.xz : at.xy) / kPatternMetres;
    const vec2 dx = (axis == 0u ? right.zy : axis == 1u ? right.xz : right.xy) / kPatternMetres;
    const vec2 dy = (axis == 0u ? down.zy : axis == 1u ? down.xz : down.xy) / kPatternMetres;
    const vec4 fine = textureGrad(patterns, vec3(place, pattern - 1.0), dx, dy);
    const vec3 large = 2.0 * textureLod(patterns, vec3(place / kLarger, pattern - 1.0), log2(max(max(length(dx), length(dy)) / kLarger * float(textureSize(patterns, 0).x), 1.0)) + log2(kSofter)).rgb;
    made.colour = min(colour * 2.0 * fine.rgb * mix(vec3(1.0), large, kOfLarger * fine.a), vec3(1.0));
    made.rough = lean(made.normal, axis == 0u ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0), axis == 1u ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0),
                      textureGrad(pattern_reliefs, vec3(place, pattern - 1.0), dx, dy), rough);
    return made;
}
