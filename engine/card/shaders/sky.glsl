// The sky and the haze. All numbers come from view/daylight.cpp, which works them out from the air of the earth; daylight.hpp has the
// same functions for painting without a card. Needs `frame`.
layout(set = 2, binding = 0) uniform sampler2D sky_table;  // as large as kSkyTable, and under it what soft_sky() reads
const vec2 kSkyTable = vec2(32.0, 64.0), kSoftSky = vec2(16.0, 24.0);
const int kSoftSkies = 6;

// How much of the light dust sends on at an angle whose cosine is `c`. Most of it goes nearly straight on: hence the glow round the sun.
// Small grains (0.7) and a few large ones (0.95), which give the bright ring close to the sun.
float dust_turns(float c) {
    const vec2 on = vec2(0.7, 0.95), x = 1.0 + on * on - 2.0 * on * c;
    return dot(vec2(0.88, 0.12) * (1.0 - on * on) / (12.56637 * x * sqrt(x)), vec2(1.0));
}

// Below the horizon it stays as it is there. `direction` has the length 1.
vec3 sky_towards(vec3 direction) {
    // The sky is the same left and right of the sun. So the table goes across from the side away from the sun to the sun's own,
    // and up from the horizon to the highest point, with more room near the horizon, where the colours change fastest.
    const vec2 to_sun = frame.to_sun.xz;
    const float round = dot(direction.xz, to_sun) / max(sqrt(dot(direction.xz, direction.xz) * dot(to_sun, to_sun)), 1e-6);
    const vec2 at = vec2(round * 0.5 + 0.5, sqrt(clamp(direction.y, 0.0, 1.0)));
    const vec4 light = textureLod(sky_table, (at * (kSkyTable - 1.0) + 0.5) / vec2(textureSize(sky_table, 0)), 0.0);
    return light.rgb + frame.sun_light.rgb * (light.a * dust_turns(dot(direction, frame.to_sun.xyz)));
}

// The sky with land under it, blurred as a surface mirrors it that is number / 7 rough: soften() in daylight.cpp. Two lie side by side, three rows of them.
vec3 soft_sky(vec3 direction, int number) {
    const vec2 to_sun = frame.to_sun.xz;
    const float round = dot(direction.xz, to_sun) / max(sqrt(dot(direction.xz, direction.xz) * dot(to_sun, to_sun)), 1e-6);
    const vec2 at = vec2(sqrt(clamp(0.5 - 0.5 * round, 0.0, 1.0)), 0.5 + 0.5 * sign(direction.y) * sqrt(min(abs(direction.y), 1.0)));
    const vec2 corner = vec2(0.0, kSkyTable.y) + kSoftSky * vec2((number - 1) % 2, (number - 1) / 2);
    return textureLod(sky_table, (corner + at * (kSoftSky - 1.0) + 0.5) / vec2(textureSize(sky_table, 0)), 0.0).rgb;
}

// How much of a thing's light comes through the air to the eye.
float through_air(vec3 from_eye) { return exp(-length(from_eye) / frame.to_sun.w); }

// Air between us and a thing takes some of its light away and puts in the sky's. So what is far enough away looks like the sky behind it.
vec3 hazy(vec3 colour, vec3 from_eye) {
    return mix(sky_towards(from_eye / length(from_eye)), colour, through_air(from_eye));
}
