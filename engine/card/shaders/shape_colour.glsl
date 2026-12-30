// The surface of shapes. Their light follows the smooth normal; their shadow the flat triangle itself, because that is what the shadow map
// holds, and a round thing would else darken itself in stripes.
// Used by shape.frag and shape_moves.frag. Needs `frame`.
#define LAMPS_AT 10
#include "light.glsl"
#include "relief.glsl"
layout(set = 2, binding = 8) uniform sampler2DArray pictures;  // the card has turned them into light already

layout(set = 2, binding = 9) uniform sampler2DArray reliefs;   // see view/relief.hpp

layout(location = 0) in vec3 from_eye;
layout(location = 1) flat in vec4 surface;
layout(location = 2) in vec3 normal;
layout(location = 3) flat in vec4 own;
layout(location = 4) in vec2 on_image;
layout(location = 5) flat in uint layer;
layout(location = 7) in vec4 along;

float with_relief(inout vec3 upright, float rough) {
    vec3 right = along.xyz - upright * dot(upright, along.xyz);
    if (dot(right, right) < 1e-6) {  // it says nothing, or points straight out of the surface: then any way along it will do
        right = cross(upright, abs(upright.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));
    }
    right = normalize(right);
    const vec3 down = cross(upright, right) * along.w;
    return lean(upright, right, down, texture(reliefs, vec3(on_image, layer)), rough);
}

vec4 colour_of_shape() {
    const vec3 shines = own.rgb * frame.sun_light.w;
    if (surface.rgb == vec3(0.0) && shines != vec3(0.0)) {  // a lamp
        return vec4(hazy(shines, from_eye), 0.0);
    }
    vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    flat_side *= dot(flat_side, from_eye) > 0.0 ? -1.0 : 1.0;  // it looks towards the eye, or it would not be seen
    vec3 leaning = normalize(normal);
    const float rough = with_relief(leaning, surface.w);
    const vec3 light = hazy(light_from(surface.rgb * texture(pictures, vec3(on_image, layer)).rgb, vec2(rough, own.w), leaning, flat_side, from_eye, 1.0, true, shines), from_eye);
    return vec4(light, note);
}
