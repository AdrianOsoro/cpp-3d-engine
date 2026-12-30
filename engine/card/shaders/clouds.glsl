// A picture of all clouds as one sees them from the middle of the town: a round map of the sky, the highest point in its middle, the
// horizon at its rim. clouds.frag draws it once after the start, since marching through clouds is far too slow for every frame;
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
