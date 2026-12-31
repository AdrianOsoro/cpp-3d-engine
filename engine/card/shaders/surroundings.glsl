// What a surface mirrors where the picture before does not show it, because it lies beside or behind the eye: a picture taken all around from one place, see
// card/surroundings.hpp. Where nothing stands in that picture, there is the sky. Needs `frame` and surface.glsl. Without SURROUNDINGS_AT, which says where
// the picture lies, there is only the sky.
#ifdef SURROUNDINGS_AT
layout(set = 2, binding = SURROUNDINGS_AT) uniform samplerCube surroundings;  // its fourth number: how much stands there

vec3 mirrored_here(vec3 from_eye, vec3 direction, float rough) {
    const vec3 sky = mirrored_from(direction, rough);
    if (frame.around_low.w == 0.0) {
        return sky;
    }
    const vec3 low = frame.around_low.xyz, high = frame.around_high.xyz, to_wall = min(from_eye - low, high - from_eye) / (high - low);
    const float inside = clamp(min(to_wall.x, min(to_wall.y, to_wall.z)) * 20.0 + 0.5, 0.0, 1.0);  // softly, over a twentieth of the box
    if (inside == 0.0) {
        return sky;
    }
    // The picture was taken elsewhere. So the look is followed to the wall of the box, and that place is looked up (Lagarde and Zanuttini, "Local
    // image-based lighting with parallax-corrected cubemaps", 2012). For what stands at the walls that is exact.
    const vec3 way = mix(vec3(1e-5), direction, greaterThan(abs(direction), vec3(1e-5))), ends = (mix(low, high, greaterThan(way, vec3(0.0))) - from_eye) / way;
    const vec3 seen = from_eye + direction * max(min(ends.x, min(ends.y, ends.z)), 0.0) - frame.around_at.xyz;
    const float spread = rough * rough, blur = log2(1.0 + 2.0 * spread / 3.14159 * 2.0 * float(textureSize(surroundings, 0).x));
    const vec4 found = textureLod(surroundings, seen, blur) * inside;
    return found.rgb + sky * (1.0 - found.a);
}
#else
vec3 mirrored_here(vec3 from_eye, vec3 direction, float rough) { return mirrored_from(direction, rough); }
#endif
