// As colour_of_shape(), for materials that have SurfaceMaps: what they are made of is said point by point, as glTF 2.0 says it. After shape_colour.glsl, with MAPPED.
layout(set = 2, binding = MAPS_AT) uniform sampler2DArray rough_metals;  // green: rough, blue: metal
layout(set = 2, binding = MAPS_AT + 1) uniform sampler2DArray shades;    // red: how much of the light from around arrives
layout(set = 2, binding = MAPS_AT + 2) uniform sampler2DArray glows;

layout(location = 9) in vec4 on_others;   // the places on the pictures of normals, and of rough and metal
layout(location = 10) in vec4 on_more;    // and of shade, and glow
layout(location = 11) flat in vec4 more;  // how much the normals lean, how strong the shade is, how much of it is there, 1 if a picture says where it glows
layout(location = 12) in vec4 tint;       // the colour of the corners

// Where the picture of normals says that the surface looks. Returns how steep those bumps are that are too small to be seen: they spread the light as roughness
// does. A picture's x points to the right and its y up; z is worked out from them. See with_smaller_ones() in view/number_image.cpp.
float lean_as_told(inout vec3 upright) {
    const vec3 found = texture(reliefs, vec3(on_others.xy, 0.0)).xyz;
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
    vec2 look;  // rough, metal
};
Point point_here() {
    Point here;
    here.upright = upright_side();
    here.colour = surface.rgb * texture(pictures, vec3(on_image, 0.0)).rgb;
    const vec4 found = texture(rough_metals, vec3(on_others.zw, 0.0));
    const float bends = bend(here.upright), lost = lean_as_told(here.upright);
    here.look = vec2(bent(surface.w * found.g, bends + lost * lost), own.w * found.b);
    return here;
}
vec3 side_to_eye() {  // where the flat triangle itself looks
    const vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    return dot(flat_side, from_eye) > 0.0 ? -flat_side : flat_side;  // towards the eye, or it would not be seen
}
// Read after all else, so that the card has to keep nothing of it while it works out the light.
vec3 glow_here() { return own.rgb * frame.sun_light.w * texture(glows, vec3(on_more.zw, 0.0)).rgb; }

vec4 colour_of_mapped() {
    if (surface.rgb == vec3(0.0) && own.rgb != vec3(0.0) && more.w == 0.0) {  // a lamp
        return vec4(hazy(own.rgb * frame.sun_light.w, from_eye), 0.0);
    }
    const Point here = point_here();
    const vec3 side = side_to_eye();
    under_varnish = over.y > 0.0;
    vec3 light = light_from(here.colour, here.look, here.upright, side, from_eye, 1.0, true, vec3(0.0)) + glow_here();
    if (over.y > 0.0) {
        light = varnished(light, upright_side(), side);
    }
    light = hazy(light, from_eye);
    return vec4(light, note_beside(light, from_eye));
}

vec4 colour_of_mapped_glass() {  // see colour_of_glass()
    const Point here = point_here();
    vec3 mirrored, inside;
    back_from_around(vec3(1.0), vec2(here.look.x, 0.0), max(dot(here.upright, -normalize(from_eye)), 1e-4), mirrored, inside);
    const float clear = over.x, passes = clear * inside.x, a = max(1.0 - passes, 1.0 / 64.0);
    const vec3 light = light_from(here.colour * (1.0 - clear), here.look, here.upright, side_to_eye(), from_eye, 1.0, true, vec3(0.0)) + glow_here();
    return vec4(hazy(light / a, from_eye), a);
}
