// What a solid surface notes beside its colour, in the fourth number of the light, for darken.frag: how much of its light came from all around,
// for only that can be kept away by what stands near, and how much of it corners.glsl has kept away already. 0: nothing to darken.
// That number has 16 bits. Two whole numbers are laid into them so that they come back exactly; the smallest and the largest patterns are
// left out, because a card may treat those as it likes.
const uint kFirstPattern = 0x400u;

float note_of(float share, float corners) {
    const uint pattern = kFirstPattern + uint(round(clamp(share, 0.0, 1.0) * 127.0)) * 240u + uint(round(clamp(corners, 0.0, 1.0) * 239.0));
    return share <= 0.0 ? 0.0 : unpackHalf2x16(pattern).x;
}
vec2 note_from(float note) {  // x: share, y: corners
    const uint pattern = packHalf2x16(vec2(note, 0.0)) & 0xffffu;
    if (pattern < kFirstPattern) {
        return vec2(0.0, 1.0);
    }
    return vec2(float((pattern - kFirstPattern) / 240u) / 127.0, float((pattern - kFirstPattern) % 240u) / 239.0);
}
