// How shapes of triangles lie on the card. Used by the programs that draw them, and their shadows.
struct ShapeCorner {  // see view/shape.hpp
    vec4 at;       // w: normal.x
    vec4 normal;   // its y and z, then the place on a picture
    vec4 along;
};
struct ShapeThing {
    vec4 rows[3];  // from the eye
    uvec4 made;    // of what, by number; the rest is not used
};
struct Surface {  // see view/shape.hpp
    vec4 surface;  // colour; w: how rough
    vec4 own;      // light of its own; w: how much metal
    vec4 over;     // how clear, how much varnished, how rough the varnish, where its picture cuts holes
};
layout(std430, set = 0, binding = 0) readonly buffer Corners { ShapeCorner corners[]; };
layout(std430, set = 0, binding = 1) readonly buffer Things { ShapeThing things[]; };
layout(std430, set = 0, binding = 2) readonly buffer Surfaces { Surface surfaces[]; };
layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Groups {
    vec4 shift;  // to the eye from where else things are looked at: the middle of a shadow map, or the place of the surroundings
    uvec4 first;  // the group's first thing, which picture it wears, and by how much its corners lay elsewhere in the buffer of the picture before
};

vec3 place_in(ShapeThing thing, vec3 at) { return vec3(dot(thing.rows[0], vec4(at, 1.0)), dot(thing.rows[1], vec4(at, 1.0)), dot(thing.rows[2], vec4(at, 1.0))); }
