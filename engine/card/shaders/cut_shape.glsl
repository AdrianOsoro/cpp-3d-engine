// Cuts the holes of a shape. Used by shape_cut.frag, and by shape_holed_moves.frag after shape_colour.glsl with BOTH_SIDES.
#include "holes.glsl"
#ifdef MAPPED
#define COVERED covered_part(pictures, vec3(on_image, 0.0), over.w, more.z * tint.a)
#else
#define COVERED covered_part(pictures, vec3(on_image, layer), over.w)
#endif

// Of the samples of this pixel that lie on the shape only as many are kept as are covered: one, or up to eight where edges are smoothed that way.
void cut_holes() {
    // Leaves lie many deep. Had all of them the same limit at a pixel, all would have their hole there, and one saw the sky through a thick crown. So it is
    // another for each quarter of a metre further away. The golden ratio keeps those evenly apart.
    const float limit = fract(limit_of(gl_FragCoord.xy) + 0.618034 * floor(4.0 / gl_FragCoord.w));
    const int all = gl_SampleMaskIn[0], count = bitCount(all);
    int kept = int(COVERED * float(count) + limit);
    if (kept <= 0) {
        discard;
    }
    int mask = all;
    for (; kept < count; ++kept) {
        mask &= mask - 1;  // without its lowest
    }
    gl_SampleMask[0] = mask;
}
