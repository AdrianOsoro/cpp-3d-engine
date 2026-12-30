// The relief of a surface, see view/relief.hpp.

// Leans `upright`, whose length is 1, as `found` says, and gives back how rough the surface is there. `right` and `down`: where those of the picture
// point to. Slopes that are too small to be seen spread the light as roughness does.
float lean(inout vec3 upright, vec3 right, vec3 down, vec4 found, float rough) {
    const vec2 slope = (found.xy * 255.0 - 128.0) / 127.0;
    upright = normalize(upright - right * slope.x - down * slope.y);
    const float even = rough * found.w, spread = even * even;
    return found.z > 0.0 ? min(sqrt(sqrt(spread * spread + found.z * found.z)), 1.0) : even;
}
