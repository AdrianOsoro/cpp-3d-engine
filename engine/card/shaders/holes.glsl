// Holes that a picture cuts into a surface: hair, leaves, a fence. Where its fourth number is below `cut`, there is nothing. That gives a sharp edge from
// near by. In the smaller pictures, for afar, what is there is mixed with the nothing beside it: thin hair would fall below `cut` everywhere and vanish at
// once. There the fourth number is what it says, the part that is covered.

// How much of a pixel is covered, from 0 to 1.
float covered_part(sampler2DArray picture, vec3 at, float cut) {
    const float far = smoothstep(0.5, 2.0, textureQueryLod(picture, at.xy).x);
    const float there = texture(picture, at).a, over_edge = there - cut;
    return mix(clamp(over_edge / max(fwidth(over_edge), 1e-4) + 0.5, 0.0, 1.0), there, far);
}

// From 0 to 1, evenly, and as unlike its neighbours as can be: Jimenez, "Next generation post processing in Call of Duty: Advanced Warfare", 2014. With
// only one sample a pixel is there or not, so each needs a limit of its own (Wyman and McGuire, "Hashed alpha testing", 2017).
float limit_of(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); }
