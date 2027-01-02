// Where a corner lies on the pictures of a material that has SurfaceMaps. Used by all programs that draw such a shape, its shadow and its holes, so that these
// fit together. After shape.glsl, with MAPPED.
const uint kOnColour = 0u, kOnNormals = 1u, kOnRoughMetal = 2u, kOnShade = 3u, kOnGlow = 4u;

uint extra_at() { return first.w == ~0u ? 0u : 3u * (uint(gl_VertexIndex) - first.w); }
vec2 second_place() { return uintBitsToFloat(uvec2(extras[extra_at()], extras[extra_at() + 1u])); }
vec4 own_colour() { return unpackUnorm4x8(extras[extra_at() + 2u]); }

vec2 place_on(uint picture, uint made, vec2 one, vec2 two) {
    const vec4 right = all_maps[made].moved[2u * picture], down = all_maps[made].moved[2u * picture + 1u];
    const vec3 at = vec3(right.w == 0.0 ? one : two, 1.0);
    return vec2(dot(right.xyz, at), dot(down.xyz, at));
}
