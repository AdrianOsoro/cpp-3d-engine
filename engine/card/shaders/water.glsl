// Things that mirror: water and window glass. A mirror shows what lies in the direction in which the look bounces off, here the sky, its
// clouds and the sun. The flatter one looks at it, the more it mirrors: from above one sees into a river, from its bank the sky in it.
// Needs `frame`, sky.glsl and clouds.glsl.
layout(set = 2, binding = 2) uniform sampler2D waves;  // slopes towards east and south, and the mean of their squares, see view/waves.hpp

// The share of the light that bounces off (Fresnel, in Schlick's short form). `rough` is how much the slopes of a surface differ within
// a pixel: a rough surface never becomes a full mirror, since one sees mostly the sides of the waves that are turned to the eye.
float bounces(float straight, float least, float rough) {
    return least + (1.0 - least) * pow(1.0 - straight, 5.0 * exp(-2.7 * rough)) / (1.0 + 22.7 * rough * sqrt(rough));
}

// What a mirror shows towards `direction`. The sun is not in it: it is so small and bright that it is worked out by itself.
vec3 mirrored(vec3 direction, float blur) {
    return behind_clouds(sky_towards(direction), direction, blur);
}

// Where a point lies in a square of `edge` metres that repeats over the whole world. Whole metres are counted as whole numbers, so far
// from the middle of the world it stays exact. `edge` is a power of two.
vec2 in_square(vec3 from_eye, int edge) {
    return (vec2(frame.eye_metres.xz & (edge - 1)) + frame.eye_rest.xz + from_eye.xz) / float(edge);
}

// Slopes of the water in xy, how much they differ within a pixel in z. Three sizes of waves drift in different directions, so that nobody
// sees the square repeat.
vec3 waves_at(vec3 from_eye) {
    const float time = float(frame.eye_metres.w) * 0.001;  // each drift comes round after 1000 seconds, see waves_at()
    const vec3 long_ones = texture(waves, in_square(from_eye, 64) + time * vec2(0.011, 0.007)).xyz;
    const vec3 middle = texture(waves, in_square(from_eye, 16).yx + time * vec2(-0.021, 0.027)).yxz;
    const vec3 short_ones = texture(waves, in_square(from_eye, 4) + time * vec2(0.080, 0.050)).xyz;
    const vec2 slope = 0.30 * long_ones.xy + 0.26 * middle.xy + 0.22 * short_ones.xy;
    const vec3 lost = max(vec3(long_ones.z - dot(long_ones.xy, long_ones.xy), middle.z - dot(middle.xy, middle.xy), short_ones.z - dot(short_ones.xy, short_ones.xy)), 0.0);
    return vec3(slope, dot(lost, vec3(0.090, 0.068, 0.048)));
}

// rgb: the light that comes from the water. a: how much of what lies beneath is hidden.
vec4 water(vec3 colour, uint side, vec3 from_eye, float opacity) {
    const vec3 to_eye = -normalize(from_eye);
    vec3 slope = side == 2u ? waves_at(from_eye) : vec3(0.0, 0.0, 0.01);
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    outward = normalize(outward - vec3(slope.x, 0.0, slope.y));
    const float straight = max(dot(outward, to_eye), 0.02), rough = sqrt(slope.z);
    vec3 bounced = reflect(-to_eye, outward);
    bounced = normalize(vec3(bounced.x, abs(bounced.y) + 0.3 * rough, bounced.z));  // from the back of a wave the look bounces once more, upwards
    const float share = bounces(straight, 0.02, rough);
    // The sun shines from every wave that happens to be tilted so that it lies half way between eye and sun (Beckmann's distribution).
    const vec3 half_way = normalize(to_eye + frame.to_sun.xyz);
    const float spread = max(slope.z, 0.0004), up = max(dot(half_way, outward), 0.05), square = up * up;
    const float glitter = exp((square - 1.0) / (square * spread)) / (4.0 * 3.14159 * spread * square * square * max(straight, 0.1));
    const vec3 sun = frame.sun_light.rgb * min(glitter * 0.05, 40.0);
    // What the water itself sends back is light that went in, was turned round by mud and came out again: no side of it is darker.
    const vec3 body = 0.6 * colour * (frame.sky_light[2].rgb + frame.sun_light.rgb * frame.to_sun.y);
    const float hidden = 1.0 - (1.0 - opacity) * (1.0 - share);
    return vec4((body * opacity * (1.0 - share) + (mirrored(bounced, 2.0 + 14.0 * rough) + sun) * share) / hidden, hidden);
}

// A window: a smooth, even mirror over a tinted pane.
vec4 pane(vec3 colour, uint side, vec3 from_eye, float opacity) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    const vec3 to_eye = -normalize(from_eye);
    // No two panes hang exactly alike. A tilt of a third of a degree is what breaks the sky up into windows on a real tower.
    const uvec3 dice = uvec3(mix_up(cube_at(from_eye, outward, 1))) >> uvec3(0, 8, 16) & 0xffu;
    const vec3 tilted = normalize(outward + (vec3(dice) / 255.0 - 0.5) * 0.03);
    const float straight = abs(dot(tilted, to_eye));
    const float share = bounces(straight, 0.08, 0.0);  // both faces of a pane mirror, so twice what one does
    vec3 bounced = reflect(-to_eye, tilted);
    // Below the horizon there is no sky but the street and other houses: about as bright as a wall in the shade.
    const vec3 street = 0.3 * frame.sky_light[side].rgb;
    const vec3 seen = mix(street, mirrored(normalize(vec3(bounced.x, max(bounced.y, 0.0), bounced.z)), 1.0), smoothstep(-0.05, 0.25, bounced.y));
    const float hidden = 1.0 - (1.0 - opacity) * (1.0 - share);
    return vec4((colour * opacity * (1.0 - share) + seen * share) / hidden, hidden);
}
