// A picture of all clouds as one sees them from the middle of the town: a round map of the sky, the highest point in its middle, the
// horizon at its rim. clouds.frag draws it once while loading, since marching through clouds is far too slow for every frame;
// after that a cloud costs one look into this map.
//   r: how much of the sun's light comes from there, g: how much of the sky's, a: how much of what lies behind is hidden.

vec2 cloud_map_at(vec3 direction) { return direction.xz / sqrt(1.0 + max(direction.y, 0.0)) * 0.5 + 0.5; }

vec3 direction_at(vec2 at) {
    const vec2 p = at * 2.0 - 1.0;
    const float up = max(1.0 - dot(p, p), 0.0);
    return vec3(p.x * sqrt(1.0 + up), up, p.y * sqrt(1.0 + up));
}
