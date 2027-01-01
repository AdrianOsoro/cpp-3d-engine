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
#ifdef MAPPED  // what SurfaceMaps and ShapeExtra say: for programs of their own, so that whoever has neither pays nothing for it
struct Maps {  // see WornMaps in card/worn_surfaces.hpp
    vec4 look;       // rough, metal, how much its normals lean, how strong the shade is
    vec4 glows;      // w: 1 if a picture says where
    vec4 there;      // how much of it is there, below which share nothing is, whether that share mixes it with what is behind, whether it has two sides
    vec4 mirrors;    // straight on, and w: along the surface
    vec4 moved[10];  // two rows for the place on each picture; w of the first: which of the two places of the corner
};
layout(std430, set = 0, binding = 3) readonly buffer AllMaps { Maps all_maps[]; };
layout(std430, set = 0, binding = 4) readonly buffer Extras { uint extras[]; };  // three for each corner: its second place, and its colour
#define THENS_AT 5
#else
#define THENS_AT 3
#endif
layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Groups {
    vec4 shift;  // to the eye from where else things are looked at: the middle of a shadow map, or the place of the surroundings
    uvec4 first;  // the group's first thing, which picture it wears, by how much its corners lay elsewhere in the buffer of the picture before, and where they begin now, or ~0 if they have no extras
};

vec3 place_in(ShapeThing thing, vec3 at) { return vec3(dot(thing.rows[0], vec4(at, 1.0)), dot(thing.rows[1], vec4(at, 1.0)), dot(thing.rows[2], vec4(at, 1.0))); }
