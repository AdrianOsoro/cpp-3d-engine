// How much of the light from around reaches a point on a face, 1 in the open: cells beside the face keep some of it away. The same as
// open_to_sky() in corners.cpp. Behind the rectangles of each section lie its cells, one bit for each, 1 for those that shade:
// 34 by 34 for each y, rounded up to 10 times the size of a rectangle.
// Binding 6: buffers of a pixel's step are counted on after its samplers, and there are four, the sky, the shadows of the land and of
// what moves, and the light of the cells; then come the two of lamps.glsl.
layout(std430, set = 2, binding = 6) readonly buffer Rectangles { uvec4 rectangles[]; };

// Seen from the foot of a corner each of the four cells round it fills a quarter of what is around. So a wall there keeps half of the
// light away, and two walls that meet three quarters.
const float kKeptByEach = 0.25;

bool filled(uint first, ivec3 cell) {
    const uint bit = uint((cell.z + 1) * 34 + cell.x + 1);
    const uint word = bit >> 5;
    return (rectangles[first + uint(cell.y + 1) * 10u + (word >> 2)][word & 3u] >> (bit & 31u) & 1u) != 0u;
}

// The three cells in front of the face that touch one of its corners: two beside the face, and one diagonal.
float shade(uint first, ivec3 front, ivec3 u, ivec3 v) {
    const bool a = filled(first, front + u), b = filled(first, front + v);
    return a && b ? 3.0 : float(a) + float(b) + float(filled(first, front + u + v));
}

// From `a` where `part` is 0 to `b` where it is 1. A wall one cell high hides (1 - d / sqrt(1 + d * d)) / 2 of what is around at a
// distance of d cells: much at its foot, quickly less, little further out. So it goes from the darker end to the lighter by that curve,
// stretched to end after one cell, for no cell further away is looked at.
float fade(float a, float b, float part) {
    const float d = a > b ? part : 1.0 - part;
    return min(a, b) + abs(a - b) * (1.0 - sqrt(2.0) * d / sqrt(1.0 + d * d));
}

// `first` is where the section's cells for y = -1 are, or would be: only those near faces are there. `at` counts in cells from
// the section's corner.
float open_to_sky(uint first, uint side, vec3 at) {
    if (first == 0xffffffffu) {
        return 1.0;  // nothing near shades
    }
    const uint axis = side >> 1;
    ivec3 u = ivec3(0), v = ivec3(0);
    u[axis == 0u ? 2 : 0] = 1;
    v[axis == 1u ? 2 : 1] = 1;
    ivec3 front = clamp(ivec3(floor(at)), 0, 31);
    const vec3 part = clamp(at - vec3(front), 0.0, 1.0);
    // What stands on a face near the end of its cell is in the next cell.
    front[axis] = int(floor(at[axis] + ((side & 1u) == 0u ? 0.25 : -0.25)));
    const float part_u = dot(part, vec3(u)), part_v = dot(part, vec3(v));
    const float low = fade(shade(first, front, -u, -v), shade(first, front, u, -v), part_u);
    const float high = fade(shade(first, front, -u, v), shade(first, front, u, v), part_u);
    return 1.0 - kKeptByEach * fade(low, high, part_v);
}
