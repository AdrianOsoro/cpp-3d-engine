// A picture of all clouds as one sees them from the middle of the town: a round map of the sky, the highest point in its middle, the
// horizon at its rim. clouds.frag draws it once after the start, since marching through clouds is far too slow for every frame;
// after that a cloud costs one look into this map.
//   r: how much of the sun's light comes from there, g: how much of the sky's, a: how much of what lies behind is hidden.

const float kToRim = 1.5;  // more than 0 gives the sky near the horizon more room, where far clouds are small and people look most

vec2 cloud_map_at(vec3 direction) {
    const float up = max(direction.y, 0.0);
    return direction.xz / sqrt((1.0 + up) * (1.0 + kToRim * up)) * 0.5 + 0.5;
}

vec4 cloud_at(sampler2D map, vec3 direction, float blur) {
    return textureLod(map, cloud_map_at(direction), blur) * vec4(2.0, 2.0, 0.0, 1.0) * frame.shown.y;
}
vec3 behind_cloud(vec4 cloud, vec3 light) { return light * (1.0 - cloud.a) + frame.sun_light.rgb * cloud.r + frame.clouds_see.rgb * cloud.g; }

// What comes from `direction` when `light` comes from the sky behind the clouds. `map` is this map, or a smaller copy; `blur` says which
// of its sizes, 0 for the sharpest. Needs `frame`.
vec3 behind_clouds(sampler2D map, vec3 light, vec3 direction, float blur) {
    // None below the horizon, where the map would show the clouds above once more, as in a mirror. They fade over the last degree.
    const float above = smoothstep(0.0, 0.02, direction.y);
    return behind_cloud(cloud_at(map, direction, blur) * above, light);
}

vec3 direction_at(vec2 at) {
    const vec2 p = at * 2.0 - 1.0;
    const float square = min(dot(p, p), 1.0), up = (1.0 - square) / (1.0 + kToRim * square);
    return normalize(vec3(p.x, 0.0, p.y) * sqrt((1.0 + up) * (1.0 + kToRim * up)) + vec3(0.0, up, 0.0));
}
