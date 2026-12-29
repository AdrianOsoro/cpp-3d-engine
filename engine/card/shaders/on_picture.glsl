// Depth runs from 1 at the nearest plane to 0 without end: floats are finest near 0, so far things get the precision that they need,
// and nothing is ever too far to draw. Needs `frame`.
vec4 on_picture(vec3 at) {
    return vec4(dot(at, frame.right.xyz) / frame.right.w, dot(at, frame.up.xyz) / frame.up.w, frame.forward.w, dot(at, frame.forward.xyz));
}
