// As colour_of_shape(), for materials that have SurfaceMaps: what they are made of is said point by point, as glTF 2.0 says it. After shape_colour.glsl, with MAPPED.
layout(set = 2, binding = MAPS_AT) uniform sampler2DArray rough_metals;  // green: rough, blue: metal
layout(set = 2, binding = MAPS_AT + 1) uniform sampler2DArray shades;    // red: how much of the light from around arrives
layout(set = 2, binding = MAPS_AT + 2) uniform sampler2DArray glows;

layout(location = 9) in vec4 on_others;   // the places on the pictures of normals, and of rough and metal
layout(location = 10) in vec4 on_more;    // and of shade, and glow
layout(location = 11) flat in vec4 more;  // how much the normals lean, how strong the shade is, how much of it is there, and the three bits below
layout(location = 12) in vec4 tint;       // the colour of the corners
layout(location = 13) flat in vec4 mirrors;  // see mirrors_so
bool is(uint bit) { return (uint(more.w) & bit) != 0u; }
const uint kGlowPicture = 1u, kBothSides = 2u, kFades = 4u;

// Where the picture of normals says that the surface looks. Returns how steep those bumps are that are too small to be seen: they spread the light as roughness
// does. A picture's x points to the right and its y up; z is worked out from them. See with_smaller_ones() in view/number_image.cpp. Where the card has it packed, a block
// holds two numbers, and how steep they are is in a layer of its own: view/packed_texture.hpp.
float lean_as_told(inout vec3 upright) {
    vec3 found = texture(reliefs, vec3(on_others.xy, 0.0)).xyz;
    if (textureSize(reliefs, 0).z > 1) {
        found.z = texture(reliefs, vec3(on_others.xy, 1.0)).x;
    }
    const vec2 flat_part = found.xy * 2.0 - 1.0;
    vec3 right = along.xyz - upright * dot(upright, along.xyz);
    if (dot(right, right) < 1e-12) {  // see with_relief()
        right = cross(upright, abs(upright.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));
    }
    right = normalize(right);
    const vec3 down = cross(upright, right) * along.w;
    upright = normalize((right * flat_part.x - down * flat_part.y) * more.x + upright * sqrt(max(1.0 - dot(flat_part, flat_part), 1e-6)));
    return found.z * more.x;
}

struct Point {  // of the surface
    vec3 colour, upright;
    vec2 look;      // rough, metal
    float corners;  // how much of the light from around arrives
    float there;    // how much of the surface itself
};
Point point_here() {
    Point here;
    mirrors_so = mirrors;
    here.upright = normalize(normal);
    const vec4 picture = texture(pictures, vec3(on_image, 0.0));
    here.colour = surface.rgb * picture.rgb * tint.rgb;
    here.there = more.z * picture.a * tint.a;
    here.corners = 1.0 + more.y * (texture(shades, vec3(on_more.xy, 0.0)).r - 1.0);
    const vec4 found = texture(rough_metals, vec3(on_others.zw, 0.0));
    const float bends = bend(here.upright), lost = lean_as_told(here.upright);
    here.look = vec2(bent(surface.w * found.g, bends + lost * lost), own.w * found.b);
    here.upright *= gl_FrontFacing ? 1.0 : -1.0;  // bumps and all: the back of a bump is a dent
    return here;
}
vec3 side_to_eye() {  // where the flat triangle itself looks
    const vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    return dot(flat_side, from_eye) > 0.0 ? -flat_side : flat_side;  // towards the eye, or it would not be seen
}
// Read after all else, so that the card has to keep nothing of it while it works out the light.
vec3 glow_here() { return own.rgb * frame.sun_light.w * texture(glows, vec3(on_more.zw, 0.0)).rgb; }

bool is_lamp() { return surface.rgb == vec3(0.0) && own.rgb != vec3(0.0) && !is(kGlowPicture); }

vec4 colour_of_mapped() {
    if (is_lamp()) {
        return vec4(hazy(own.rgb * frame.sun_light.w, from_eye), 0.0);
    }
    const Point here = point_here();
    const vec3 side = side_to_eye();
    if (over.y > 0.0) {
        lay_varnish(upright_side());
    }
    vec3 light = light_from(here.colour, here.look, here.upright, side, from_eye, here.corners, true, vec3(0.0)) + glow_here();
    if (over.y > 0.0) {
        arrived *= here.corners, mirrors_so = kAsGlass;
        light = varnished(light, upright_side(), side);
    }
    light = hazy(light, from_eye);
    return vec4(light, note_beside(light, from_eye));
}

#ifdef PANE
// What light passes through, see colour_of_glass(), and what is only in part there. Of that nothing stays as bright as it was: where there is none of it, there
// is also nothing that mirrors.
vec4 colour_of_mapped_glass() {
    both_surfaces = over.x > 0.0;  // what only fades is no pane
    const Point here = point_here();
    const float there = is(kFades) ? here.there : 1.0;
    if (is_lamp()) {
        return vec4(hazy(own.rgb * frame.sun_light.w, from_eye), there);
    }
    const vec3 side = side_to_eye();
    const bool varnished_over = over.y > 0.0 && over.x == 0.0;
    const vec4 at_once = mirrored_by_pane(here.look, here.upright, from_eye);
    const float hidden = hidden_by_pane(over.x, here.look, at_once);
    if (varnished_over) {
        lay_varnish(upright_side());
    }
    vec3 light = light_from(here.colour, here.look, at_once, here.upright, side, from_eye, here.corners, true, vec3(0.0)) + glow_here();
    if (varnished_over) {
        arrived *= here.corners, mirrors_so = kAsGlass, both_surfaces = false;
        light = varnished(light, upright_side(), side);
    }
    const vec4 seen = through_pane(light, hidden, from_eye);
    return vec4(seen.rgb, seen.a * there);
}
#endif
