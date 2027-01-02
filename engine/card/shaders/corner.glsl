// How a corner of a shape lies on the card: CardCorner in render/packed_corner.hpp, 28 bytes. Used by all programs that read or write some.
struct CardCorner {
    float x, y, z;
    uint normal;  // two numbers of 16 bits, a direction folded onto a square
    uint along;   // the same, but the second has only 15 bits; the last bit says that `side` is -1
    float right, down;
};
struct ShapeCorner {  // see view/shape.hpp
    vec3 at, normal;
    vec2 texture_at;
    vec4 along;  // w: the side
};

vec3 unfolded(vec2 v) {
    vec3 out_ = vec3(v, 1.0 - abs(v.x) - abs(v.y));
    if (out_.z < 0.0) {
        out_.xy = (1.0 - abs(v.yx)) * vec2(v.x < 0.0 ? -1.0 : 1.0, v.y < 0.0 ? -1.0 : 1.0);
    }
    return normalize(out_);
}
vec2 folded(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    return n.z < 0.0 ? (1.0 - abs(n.yx)) * vec2(n.x < 0.0 ? -1.0 : 1.0, n.y < 0.0 ? -1.0 : 1.0) : n.xy;
}

ShapeCorner opened(CardCorner c) {
    const ivec2 way = ivec2(bitfieldExtract(int(c.along), 0, 16), bitfieldExtract(int(c.along), 17, 15));
    return ShapeCorner(vec3(c.x, c.y, c.z), unfolded(unpackSnorm2x16(c.normal)), vec2(c.right, c.down), vec4(unfolded(vec2(way) / vec2(32767.0, 16383.0)), (c.along & 0x10000u) != 0u ? -1.0 : 1.0));
}
CardCorner closed(vec3 at, vec3 normal, vec3 along, float side, vec2 texture_at) {
    const vec2 way = folded(along);
    const uint first = uint(int(round(way.x * 32767.0))) & 0xffffu, second = uint(int(round(way.y * 16383.0))) << 17;
    return CardCorner(at.x, at.y, at.z, packSnorm2x16(folded(normal)), first | second | (side < 0.0 ? 0x10000u : 0u), texture_at.x, texture_at.y);
}
