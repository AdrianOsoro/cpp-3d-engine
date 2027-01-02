// Where each corner of a shape was in the picture before. Used by shape_moves.vert and shape_mapped_moves.vert, after shape_corner.glsl.
layout(std430, set = 0, binding = THENS_AT) readonly buffer Thens { vec4 thens[]; };  // three rows for each thing, from the old eye. All 0 if nobody knows
layout(std430, set = 0, binding = THENS_AT + 1) readonly buffer Befores { CardCorner befores[]; };  // the corners then: of a shape that does not change, the same
layout(location = 6) out vec3 from_old_eye;

void main() {
    put_corner();
    const uint row = 3u * (first.x + gl_InstanceIndex);
    const CardCorner then = befores[uint(gl_VertexIndex) + first.z];
    const vec4 own = vec4(then.x, then.y, then.z, 1.0);
    from_old_eye = vec3(dot(thens[row], own), dot(thens[row + 1u], own), dot(thens[row + 2u], own));
}
