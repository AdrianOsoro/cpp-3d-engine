// The light from around on a dull face, from the two grids of view/bounced_light.hpp: light_on() there does the same. Needs `frame` and surface.glsl.
// PROBES_AT says where the grids lie.
// x and z lie in each picture. The pictures: a row upwards for light from the east, then one for the west and so on, as Side has them; first all of the fine
// grid, then all of the coarse one. The fourth number: whether the probe counts, and the light of one that does not is 0. So a mean of neighbours, divided by
// the mean of that, is the mean of those that do.
layout(set = 2, binding = PROBES_AT) uniform sampler2DArray probes;

vec4 probes_on(int side, vec3 at, float high, float first) {
    const vec2 size = vec2(textureSize(probes, 0).xy);
    const float below = min(floor(at.y), high - 2.0), layer = first + float(side) * high + below;
    const vec2 on_picture = (at.xz + 0.5) / size;
    return mix(textureLod(probes, vec3(on_picture, layer), 0.0), textureLod(probes, vec3(on_picture, layer + 1.0), 0.0), at.y - below);
}

// The walls between probes (view/probe_walls.hpp) lie in the same stack behind the light of both grids, four numbers a point: for each cube of the fine grid where its
// first cut is, then the cuts, two points each, then the pieces, two each, with how much each of the eight probes counts.
vec4 of_walls(int number) {
    const ivec2 size = textureSize(probes, 0).xy;
    const int each = size.x * size.y, layer = 6 * int(frame.probes_size.y + frame.wide_size.y) + number / each, in_it = number % each;
    return texelFetch(probes, ivec3(in_it % size.x, in_it / size.x, layer), 0);
}

// The mean of those of the eight that see this point. `cube`, `at`: of the grid, and the point from its low corner. `near_by`: how near each of the eight is. w: 0 if
// nothing cuts this cube.
vec4 past_walls(vec3 cube, vec3 at, vec3 near_by, vec3 normal, vec3 size) {
    const vec3 cubes = size - 1.0;
    vec4 next = of_walls(int((cube.y * cubes.z + cube.z) * cubes.x + cube.x));
    if (next.z == 0.0) {
        return vec4(0.0);
    }
    for (int i = 0; i < 8 && next.x >= 0.0; ++i) {
        const int number = int(next.x) * 1024 + int(next.y);
        const vec4 plane = of_walls(number), to = of_walls(number + 1);
        next.xy = dot(at, plane.xyz) > plane.w ? to.xy : to.zw;
    }
    const int piece = int(-next.x - 1.0) * 1024 + int(next.y);
    const vec4 low = of_walls(piece), high = of_walls(piece + 1);
    const vec3 share = normal * normal;
    const ivec3 sides = ivec3(normal.x >= 0.0 ? 0 : 1, normal.y >= 0.0 ? 2 : 3, normal.z >= 0.0 ? 4 : 5);
    vec4 sum = vec4(0.0);
    for (int k = 0; k < 8; ++k) {
        const ivec3 corner = ivec3(k & 1, k >> 1 & 1, k >> 2);
        const float sees = k < 4 ? low[k] : high[k - 4];
        if (sees == 0.0) {
            continue;
        }
        const vec3 near_one = mix(1.0 - near_by, near_by, vec3(corner));
        const float counts = max(near_one.x * near_one.y * near_one.z, 0.002) * sees;
        const ivec3 probe = ivec3(cube) + corner;
        for (int axis = 0; axis < 3; ++axis) {
            if (share[axis] > 0.001) {
                sum += texelFetch(probes, ivec3(probe.xz, int(float(sides[axis]) * size.y) + probe.y), 0) * (counts * share[axis]);
            }
        }
    }
    return vec4(sum.a == 0.0 ? vec3(0.0) : sum.rgb / sum.a, 1.0);
}

// From one grid. `low`, `grid`: as `frame` has them; `first`: of its pictures; `slowly`: there is another one round it. w: how much of it counts.
vec4 from_grid(vec3 from_eye, vec3 side, vec3 normal, vec4 low, vec4 grid, float first, bool slowly) {
    const vec3 size = grid.xyz, there = (from_eye - low.xyz) * low.w, at = there + side * 0.3, last = size - 1.0, beyond = max(-at, at - last);
    const vec2 steps = slowly ? clamp(last.xz * 0.6, 1.0, 16.0) : vec2(1.0), holds = (0.5 + steps - beyond.xz) / steps;
    const float inside = clamp(min(1.5 - beyond.y, min(holds.x, holds.y)), 0.0, 1.0);
    if (inside == 0.0) {
        return vec4(0.0);
    }
    const vec3 held = clamp(at, vec3(0.0), last), share = normal * normal;
    if (grid.w != 0.0) {
        const vec3 cube = min(floor(held), last - 1.0);
        const vec3 asked = there + side * 0.015, outside = max(-asked, asked - last);
        const vec4 past = past_walls(cube, asked - cube, held - cube, normal, size);
        if (past.w != 0.0) {
            return max(outside.x, max(outside.y, outside.z)) > 0.5 ? vec4(0.0) : vec4(past.rgb, inside);  // further out nobody has looked on which side of the wall it is
        }
    }
    const vec4 found = probes_on(normal.x >= 0.0 ? 0 : 1, held, size.y, first) * share.x + probes_on(normal.y >= 0.0 ? 2 : 3, held, size.y, first) * share.y + probes_on(normal.z >= 0.0 ? 4 : 5, held, size.y, first) * share.z;
    return found.a < 1.0 / 256.0 ? vec4(0.0) : vec4(found.rgb / found.a, inside);
}

// `side`: where the flat face itself looks. Its light is looked up a little before it, or probes behind it would count. `open`: how much of the sky reaches the
// point, as the cells know it. That is for where there are no probes: they have seen for themselves what stands before the sky.
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal, float open) {
    vec4 fine = vec4(0.0);
    if (frame.probes_low.w != 0.0) {
        fine = from_grid(from_eye, side, normal, frame.probes_low, frame.probes_size, 0.0, frame.wide_low.w != 0.0);
        if (fine.w == 1.0) {
            return fine.rgb;
        }
    }
    vec3 round = sky_light_on(normal) * open;
    if (frame.wide_low.w != 0.0) {
        const vec4 wide = from_grid(from_eye, side, normal, frame.wide_low, frame.wide_size, 6.0 * frame.probes_size.y, true);
        round = mix(round, wide.rgb, wide.w);
    }
    return mix(round, fine.rgb, fine.w);
}
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal) { return light_around_on(from_eye, side, normal, 1.0); }
