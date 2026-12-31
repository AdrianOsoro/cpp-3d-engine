// Cuts the holes of a shape. Used by shape_cut.frag, and by shape_holed_moves.frag after shape_colour.glsl with BOTH_SIDES.
#include "holes.glsl"

// Of the samples of this pixel that lie on the shape only as many are kept as are covered: one, or up to eight where edges are smoothed that way.
void cut_holes() {
    const int all = gl_SampleMaskIn[0], count = bitCount(all);
    int kept = int(covered_part(pictures, vec3(on_image, layer), over.w) * float(count) + limit_of(gl_FragCoord.xy));
    if (kept <= 0) {
        discard;
    }
    int mask = all;
    for (; kept < count; ++kept) {
        mask &= mask - 1;  // without its lowest
    }
    gl_SampleMask[0] = mask;
}
