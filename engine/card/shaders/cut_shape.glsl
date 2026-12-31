// The edge of a hole in a shape. Used by shape_holed.frag and shape_holed_moves.frag, after shape_colour.glsl with BOTH_SIDES.
// Of the four samples of a pixel only as many are kept as the edge covers. If there is but one, it is kept or not.
#include "holes.glsl"

void cut_holes() {
    const float over_edge = how_there(pictures, vec3(on_image, layer), over.w);
    const float covered = clamp(over_edge / max(fwidth(over_edge), 1e-4) + 0.5, 0.0, 1.0);
    if (covered < 0.125) {
        discard;
    }
    gl_SampleMask[0] = covered > 0.875 ? 15 : covered > 0.625 ? 7 : covered > 0.375 ? 3 : 2;
}
