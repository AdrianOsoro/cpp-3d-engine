// The surface of shapes. Their light follows the smooth normal; their shadow the flat triangle itself, because that is what the shadow map
// holds, and a round thing would else darken itself in stripes.
// Used by shape.frag and shape_moves.frag. Needs `frame`.
#define LAMPS_AT 8
#include "light.glsl"
layout(set = 2, binding = 7) uniform sampler2DArray pictures;  // the card has turned them into light already

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 surface;
layout(location = 2) in vec3 normal;
layout(location = 3) flat in vec4 own;
layout(location = 4) in vec2 on_image;
layout(location = 5) flat in uint layer;

vec4 colour_of_shape() {
    const vec3 shines = own.rgb * frame.sun_light.w;
    if (surface.rgb == vec3(0.0) && shines != vec3(0.0)) {  // a lamp
        return vec4(hazy(shines, from_eye), 0.0);
    }
    vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    flat_side *= dot(flat_side, from_eye) > 0.0 ? -1.0 : 1.0;  // it looks towards the eye, or it would not be seen
    const vec3 light = hazy(light_from(surface.rgb * texture(pictures, vec3(on_image, layer)).rgb, vec2(surface.w, own.w), normalize(normal), flat_side, from_eye, 1.0, true, shines), from_eye);
    return vec4(light, note);
}
