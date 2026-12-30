// How the boxes of models lie on the card. Used by the programs that draw them, and their shadows.
// First the boxes, three words of four numbers each:
//   lowest corner, part; highest corner, nothing; the colours of its six sides, 16 bits each, and nothing
// then the palette, two words for each colour: red, green, blue, and opacity + 2 if it glows; how rough, how much metal.
layout(std430, set = 0, binding = 0) readonly buffer Models { uvec4 model[]; };
layout(std430, set = 0, binding = 1) readonly buffer Placements { vec4 rows[]; };  // three for each part of each thing, from the eye
layout(std430, set = 0, binding = 2) readonly buffer Variants { uint variants[]; };  // one for each thing
layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Groups {
    uvec4 group;  // its first placement, its first thing, how many parts and colours the model has
    uvec4 more;   // where the palette begins; 1 if what is clear is wanted, 0 if what is solid
    vec4 shift;   // for shadows: from the middle of the map to the eye
};


// The corners of a box's side, by the bits of their number: 1 is high x, 2 high y, 4 high z. draw/models.cpp has the same.
const uint kCorners[24] = uint[](1, 3, 7, 5, 0, 4, 6, 2, 2, 6, 7, 3, 0, 1, 5, 4, 4, 5, 7, 6, 0, 2, 3, 1);
const uint kTwoTriangles[6] = uint[](0, 1, 2, 0, 2, 3);

struct Corner {
    vec3 at;        // from the eye
    vec4 own;       // the same as the model has it
    uint row;       // where the placement of its part begins
    vec4 material;  // colour, and opacity + 2 if it glows
    vec2 look;      // how rough, how much metal
    vec3 normal;
    bool wanted;    // if not, its side is for the other pass
};
Corner corner_of_model() {
    const uint box = gl_VertexIndex / 36 * 3, side = gl_VertexIndex % 36 / 6;
    const uint corner = kCorners[side * 4 + kTwoTriangles[gl_VertexIndex % 6]];
    const uint thing = gl_InstanceIndex;
    const uint colour = model[box + 2][side >> 1] >> (side & 1u) * 16u & 0xffffu;
    Corner made;
    const uint word = more.x + (variants[group.y + thing] * group.w + colour) * 2u;
    made.material = uintBitsToFloat(model[word]);
    made.look = uintBitsToFloat(model[word + 1u].xy);
    const bool clear = (made.material.a >= 2.0 ? made.material.a - 2.0 : made.material.a) < 1.0;
    const vec3 low = uintBitsToFloat(model[box].xyz), high = uintBitsToFloat(model[box + 1].xyz);
    const vec4 at = vec4(mix(low, high, bvec3(corner & 1u, corner & 2u, corner & 4u)), 1.0);
    const uint row = (group.x + thing * group.z + model[box].w) * 3u;
    made.own = at;
    made.row = row;
    made.at = vec3(dot(rows[row], at), dot(rows[row + 1], at), dot(rows[row + 2], at));
    const uint axis = side >> 1;
    made.normal = vec3(rows[row][axis], rows[row + 1][axis], rows[row + 2][axis]) * ((side & 1u) == 0u ? 1.0 : -1.0);
    made.wanted = clear == (more.y == 1u);
    return made;
}
