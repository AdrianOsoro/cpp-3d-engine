// How much of the light from around reaches a point, by the levels that spread from cell to cell: view/lit_cells.cpp has the same. Needs `frame`.
layout(set = 2, binding = 3) uniform sampler2DArray lit_cells;  // a layer for each step along z; the sky's level, that of what glows, and whether the cell is open; see LitTexels

// xy: the mean of the open cells round a point, 0 if none is. z: how much of what is round it is open.
vec3 level_at(vec3 in_box, vec3 size) {
    const vec3 at = in_box + frame.cells_turn.xyz;
    const float before = floor(at.z - 0.5);
    const vec2 layers = mod(vec2(before, before + 1.0), size.z);
    const vec3 texel = mix(textureLod(lit_cells, vec3(at.xy / size.xy, layers.x), 0.0).rgb, textureLod(lit_cells, vec3(at.xy / size.xy, layers.y), 0.0).rgb, at.z - 0.5 - before);
    return vec3(texel.z < 1.0 / 255.0 ? vec2(0.0) : min(texel.xy / texel.z, vec2(1.0)), texel.z);
}

// x: the share of the sky, y: that of what glows. `side`: where the flat face looks, `normal`: where it seems to.
// Levels fall evenly, light does not: the square is close to what an opening gives that is ever further away.
vec2 reaches(vec3 from_eye, vec3 side, vec3 normal) {
    if (frame.cells_low.w == 0.0) {
        return vec2(1.0, 0.0);
    }
    const vec3 size = vec3(textureSize(lit_cells, 0));
    vec3 in_box = from_eye + side * 0.5 - frame.cells_low.xyz;
    const vec2 edges = min(in_box.xz, size.xz - in_box.xz);
    const float known = clamp((min(edges.x, edges.y) - 16.0) / 8.0, 0.0, 1.0);
    if (known == 0.0 || in_box.y >= size.y) {
        return vec2(1.0, 0.0);
    }
    in_box.y = clamp(in_box.y, 0.5, size.y - 0.5);
    const vec2 level = level_at(in_box, size).xy;
    float glow = level.y * level.y;
    if (glow > 0.0) {
        // Where the level rises, there the light comes from. It rises by 1/15 for each cell at most: a face that looks that way gets more.
        // Where the way ahead is closed, nobody can tell. Where it falls, nothing is taken away: a lamp on the ceiling lies beside it, not behind.
        const vec3 ahead = vec3(in_box.x + normal.x, clamp(in_box.y + normal.y, 0.5, size.y - 0.5), in_box.z + normal.z);
        const vec3 then = level_at(ahead, size);
        glow *= 1.0 + 0.5 * then.z * clamp((then.y - level.y) * 15.0, 0.0, 1.0);
    }
    return mix(vec2(1.0, 0.0), vec2(level.x * level.x, glow), known);
}
