// A picture of all clouds as one sees them from the middle of the town: a round map of the sky, the highest point in its middle, the
// horizon at its rim. clouds.frag draws it once while loading, since marching through clouds is far too slow for every frame;
// after that a cloud costs one look into this map.
//   r: how much of the sun's light comes from there, g: how much of the sky's, a: how much of what lies behind is hidden.

const float kToRim = 1.5;  // more than 0 gives the sky near the horizon more room, where far clouds are small and people look most

vec2 cloud_map_at(vec3 direction) {
    const float up = max(direction.y, 0.0);
    return direction.xz / sqrt((1.0 + up) * (1.0 + kToRim * up)) * 0.5 + 0.5;
}

vec3 direction_at(vec2 at) {
    const vec2 p = at * 2.0 - 1.0;
    const float square = min(dot(p, p), 1.0), up = (1.0 - square) / (1.0 + kToRim * square);
    return normalize(vec3(p.x, 0.0, p.y) * sqrt((1.0 + up) * (1.0 + kToRim * up)) + vec3(0.0, up, 0.0));
}

#ifndef DRAWS_CLOUDS
layout(set = 2, binding = 1) uniform sampler2D cloud_map;

// What comes from `direction` when `light` comes from the sky behind the clouds. `blur`: 0 sharp, one more makes it half as sharp.
vec3 behind_clouds(vec3 light, vec3 direction, float blur) {
    const vec4 cloud = textureLod(cloud_map, cloud_map_at(direction), blur) * vec4(2.0, 2.0, 0.0, 1.0);
    return light * (1.0 - cloud.a) + frame.sun_light.rgb * cloud.r + (frame.sky_light[2].rgb + frame.sky_light[3].rgb) * cloud.g;
}
#endif
