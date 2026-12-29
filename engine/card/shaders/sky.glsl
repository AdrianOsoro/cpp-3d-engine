// The sky and the haze. All numbers come from view/daylight.cpp, which works them out from the air of the earth; daylight.hpp has the
// same functions for painting without a card. Needs `frame`.
layout(set = 2, binding = 0) uniform sampler2D sky_table;

// How much of the light dust sends on at an angle whose cosine is `c`. Most of it goes nearly straight on: hence the glow round the sun.
float dust_turns(float c) {
    const float x = 1.49 - 1.4 * c;
    return 0.51 / (12.56637 * x * sqrt(x));
}

// Below the horizon it stays as it is there. `direction` has the length 1.
vec3 sky_towards(vec3 direction) {
    // The sky is the same left and right of the sun. So the table goes across from the side away from the sun to the sun's own,
    // and up from the horizon to the highest point, with more room near the horizon, where the colours change fastest.
    const vec2 to_sun = frame.to_sun.xz;
    const float round = dot(direction.xz, to_sun) / max(sqrt(dot(direction.xz, direction.xz) * dot(to_sun, to_sun)), 1e-6);
    const vec2 at = vec2(round * 0.5 + 0.5, sqrt(clamp(direction.y, 0.0, 1.0)));
    const vec2 size = vec2(textureSize(sky_table, 0));
    const vec4 light = textureLod(sky_table, (at * (size - 1.0) + 0.5) / size, 0.0);
    return light.rgb + frame.sun_light.rgb * (light.a * dust_turns(dot(direction, frame.to_sun.xyz)));
}

// Air between us and a thing takes some of its light away and puts in the sky's. So what is far enough away looks like the sky behind it.
vec3 hazy(vec3 colour, vec3 from_eye) {
    const float far = length(from_eye);
    return mix(sky_towards(from_eye / far), colour, exp(-far / frame.to_sun.w));
}
