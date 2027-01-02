// The light from around on a dull face, from the two grids of view/bounced_light.hpp: light_on() there does the same. Needs `frame` and surface.glsl.
// PROBES_AT says where the grids lie.
// x and z lie in each picture. The pictures: a row upwards for light from the east, then one for the west and so on, as Side has them; first all of the fine
// grid, then all of the coarse one. The fourth number: whether the probe counts, and the light of one that does not is 0. So a mean of neighbours, divided by
// the mean of that, is the mean of those that do.
layout(set = 2, binding = PROBES_AT) uniform sampler2DArray probes;

// Where a point lies in the stack: on a picture, and how far between that one and the next. `stride`: so many pictures further is the light from the next side.
struct InStack {
    vec2 at;
    float first, stride, up;
    float counts;  // how much of it does; for the rest there is what lies round that grid
};
// For a point: where it lies in both grids, and how much of the sky reaches it if neither knows.
struct AmongProbes {
    InStack fine, wide;
    float open;
};

vec4 on_one_side(int side, InStack it) {
    const float layer = it.first + float(side) * it.stride;
    return mix(textureLod(probes, vec3(it.at, layer), 0.0), textureLod(probes, vec3(it.at, layer + 1.0), 0.0), it.up);
}
vec3 on_face(vec3 normal, InStack it) {
    const vec3 share = normal * normal;
    const vec4 found = on_one_side(normal.x >= 0.0 ? 0 : 1, it) * share.x + on_one_side(normal.y >= 0.0 ? 2 : 3, it) * share.y + on_one_side(normal.z >= 0.0 ? 4 : 5, it) * share.z;
    return found.rgb / found.a;  // never 0: what has probes that count for nothing is read from a small grid
}

// How much the corners that hold on beyond the grid have to say there: a bit for each in `corners`. `part`: how far the point is from one to the next.
float held_by(uint corners, vec3 part) {
    const vec4 on_low = vec4((uvec4(corners) >> uvec4(0u, 2u, 4u, 6u)) & 1u), on_high = vec4((uvec4(corners) >> uvec4(1u, 3u, 5u, 7u)) & 1u), along = mix(on_low, on_high, part.x);
    const vec2 up = mix(along.xz, along.yw, part.y);
    return mix(up.x, up.y, part.z);
}

// In one grid. `low`, `size`: as `frame` has them; `first`: of its pictures; `cubes`: of those that say how each cube of eight probes is read; `slowly`: there is
// another grid round it.
// What they say is a place in the stack, and as the fourth number what lies there. 0: read the grid itself. 2: a small grid, two points each way, for this
// cube or for one piece of it, because some of its probes count for nothing there. 3: no probe here knows anything. 1: walls cut
// this cube (view/probe_walls.hpp), and there a tree begins, 16 points in a row. Each of them is a plane, longer than 1 by as much as it is far to the point
// for what lies before it, with that for what lies behind it next; or the end, which is such a place again, with 1000 more. What lies behind the point of the fourth number
// says for each corner of the cube whether it holds on beyond the grid (holding_corners() in view/light_probes.hpp).
InStack in_grid(vec3 from_eye, vec3 side, vec4 low, vec3 grid, float first, float cubes, bool slowly) {
    const vec3 there = (from_eye - low.xyz) * low.w, at = there + side * 0.3, last = grid - 1.0, beyond = max(-at, at - last), held = clamp(at, vec3(0.0), last);
    const vec2 steps = slowly ? clamp(last.xz * 0.6, 1.0, 16.0) : vec2(1.0), holds = (0.5 + steps - beyond.xz) / steps, size = vec2(textureSize(probes, 0).xy);
    const vec3 cube = min(floor(held), last - 1.0);
    InStack it = InStack((held.xz + 0.5) / size, first + cube.y, grid.y, held.y - cube.y, clamp(min(1.5 - beyond.y, min(holds.x, holds.y)), 0.0, 1.0));
    if (it.counts == 0.0) {
        return it;
    }
    vec4 to = texelFetch(probes, ivec3(cube.xz, cubes + cube.y), 0);
    // On which side of a wall the point is, is asked a little before its face, and a little nearer to the eye: where two walls meet, a point of one lies on the plane of the other, or by
    // rounding behind it, and would be lit from there. What the eye sees has the eye's side of every wall before it.
    const vec3 asked = there + (side - normalize(from_eye)) * 0.015, outside = max(-asked, asked - last);
    const float out_by = clamp(max(outside.x, max(outside.y, outside.z)) * 2.0 - 1.0, 0.0, 1.0);  // further out nobody has looked which side of a wall a point is on
    if (out_by > 0.0) {
        it.counts *= 1.0 - out_by * (1.0 - held_by(uint(fract(to.w) * 256.0 + 0.5), held - cube));
    }
    to.w = floor(to.w);
    if (to.w == 1.0) {
        const ivec3 tree = ivec3(to.xyz);
        to = texelFetch(probes, tree, 0);
        for (int i = 0; i < 8 && to.w < 900.0; ++i) {
            const int next = int(length(to.xyz) + 0.5) + (dot(asked - cube, to.xyz) > to.w ? 0 : 1);
            to = texelFetch(probes, tree + ivec3(next & 15, next >> 4, 0), 0);
        }
        to.w -= 1000.0;
    }
    if (to.w == 2.0) {
        it.at = (to.xy + 0.5 + held.xz - cube.xz) / size, it.first = to.z, it.stride = 2.0;
    } else if (to.w == 3.0) {
        it.counts = 0.0;
    }
    return it;
}

// Once for each point, however many faces are then asked for. `side`: where the flat face itself looks. Its light is looked up a little before it, or probes behind
// it would count. `open`: how much of the sky reaches the point, as the cells know it. That is for where there are no probes: they have seen for themselves what
// stands before the sky.
AmongProbes among_probes(vec3 from_eye, vec3 side, float open) {
    AmongProbes place;
    place.fine.counts = place.wide.counts = 0.0;
    place.open = open;
    const float cubes = 6.0 * (frame.probes_size.y + frame.wide_size.y);
    if (frame.probes_low.w != 0.0) {
        place.fine = in_grid(from_eye, side, frame.probes_low, frame.probes_size.xyz, 0.0, cubes, frame.wide_low.w != 0.0);
    }
    if (place.fine.counts < 1.0 && frame.wide_low.w != 0.0) {
        place.wide = in_grid(from_eye, side, frame.wide_low, frame.wide_size.xyz, 6.0 * frame.probes_size.y, cubes + frame.probes_size.y, true);
    }
    return place;
}
const float kLittleSky = 4.0;  // one over how much of the sky that is
vec3 light_around_on(AmongProbes place, vec3 normal) {
    vec3 light = vec3(0.0);
    if (place.fine.counts < 1.0) {
        light = sky_light_on(normal) * place.open;
        if (place.wide.counts > 0.0) {
            // The coarse grid knows no walls. In a closed house of cells the sky reaches nothing, and then it is dark; where a little of it does, all that the grid says holds.
            light = mix(light, on_face(normal, place.wide) * min(place.open * kLittleSky, 1.0), place.wide.counts);
        }
    }
    return place.fine.counts > 0.0 ? mix(light, on_face(normal, place.fine), place.fine.counts) : light;
}
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal) { return light_around_on(among_probes(from_eye, side, 1.0), normal); }
