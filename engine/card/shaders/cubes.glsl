// Small cubes at fixed places in the world, each with a number of its own that looks thrown by dice. Needs `frame`.
uint mix_up(ivec3 at) {
    uint h = uint(at.x) * 0x8da6b343u ^ uint(at.y) * 0xd8163841u ^ uint(at.z) * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ h >> 15;
}

// Which small cube of the world a point on a face lies in, `parts` to a metre. It looks a little behind the face, because
// the face itself is the border of two.
ivec3 cube_at(vec3 from_eye, vec3 outward, int parts) {
    return frame.eye_metres.xyz * parts + ivec3(floor((frame.eye_rest.xyz + from_eye - outward * 0.01) * float(parts)));
}
