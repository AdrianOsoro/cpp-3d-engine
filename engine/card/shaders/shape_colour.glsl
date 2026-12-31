// The surface of shapes. Their light follows the smooth normal; their shadow the flat triangle itself, because that is what the shadow map
// holds, and a round thing would else darken itself in stripes.
// Used by shape.frag, shape_moves.frag and those with holes, which define BOTH_SIDES. Needs `frame`.
#ifdef TAKES_SURROUNDINGS
#define PROBES_AT 10
#define LAMPS_AT 11
#else
#define SURROUNDINGS_AT 10
#define PROBES_AT 11
#define LAMPS_AT 12
#endif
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
layout(location = 8) flat in vec4 over;  // x: how much light passes through, y: how much of it is varnished, z: how rough the varnish is, w: see holes.glsl

#ifdef BOTH_SIDES
vec3 upright_side() { return gl_FrontFacing ? normalize(normal) : -normalize(normal); }
#else
vec3 upright_side() { return normalize(normal); }
#endif

// By how much a surface bends within one pixel, squared. All the sides that lie in it mirror together, as the small bumps of a rough surface do. After
// Tokuyoshi and Kaplanyan, "Improved Geometric Specular Antialiasing" (2019); the two numbers are theirs. 0 for flat things.
float bend(vec3 upright) {
    const float kPixel = 0.15915494, kMost = 0.18;  // how wide a pixel looks, squared; and never more than this, or edges would go dull
    const vec3 right = dFdx(upright), down = dFdy(upright);
    return min(2.0 * kPixel * (dot(right, right) + dot(down, down)), kMost) * float(frame.eye_metres.w);
}
float bent(float rough, float bends) { return min(sqrt(sqrt(rough * rough * rough * rough + bends)), 1.0); }

float with_relief(inout vec3 upright, float rough) {
    vec3 right = along.xyz - upright * dot(upright, along.xyz);
    if (dot(right, right) < 1e-6) {  // it says nothing, or points straight out of the surface: then any way along it will do
        right = cross(upright, abs(upright.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));
    }
    right = normalize(right);
    const vec3 down = cross(upright, right) * along.w;
    return lean(upright, right, down, texture(reliefs, vec3(on_image, layer)), rough);
}

// Clear varnish over a surface, as on a car: it mirrors sharply by itself, and what it mirrors does not reach the paint below. It is smooth where the
// paint has bumps.
vec3 varnished(vec3 below, vec3 upright, vec3 side) {
    const vec3 to_eye = -normalize(from_eye);
    const float across = max(dot(upright, to_eye), 1e-4), bends = bend(upright), rough = bent(over.z, bends);
    vec3 mirrored, inside;
    back_from_around(vec3(0.0), vec2(over.z, 0.0), sqrt(min(across * across + bends, 1.0)), mirrored, inside);  // the bend turns a part of the pixel towards the eye
    const vec3 bounced = upright * (2.0 * across) - to_eye;
    vec4 found = mirrored_in_picture(from_eye, side, bounced, rough * rough);
    found = shared_by_four(vec4(without_glitter(found.rgb) * found.a, found.a), rough * rough * smoothstep(0.15, 0.45, across));
    const vec3 seen = mix(mirrored_here(from_eye, bounced, rough) * arrived.x + frame.cells_glow.rgb * arrived.y, vec3(0.0), found.a) + found.rgb;
    const vec3 sun = frame.sun_light.rgb * back_from_sun(vec3(0.0), vec2(rough, 0.0), upright, to_eye, frame.to_sun.xyz) * sunlit;
    const vec3 left = below * (1.0 - over.y * mirrored);
    const vec3 light = left + over.y * (seen * mirrored + sun);
    const vec2 noted = note_from(note);
    const vec3 bright = vec3(0.2126, 0.7152, 0.0722);
    note = note_of(noted.x * dot(left, bright) / max(dot(light, bright), 1e-6), noted.y);
    return light;
}

vec4 colour_of_shape() {
    const vec3 shines = own.rgb * frame.sun_light.w;
    if (surface.rgb == vec3(0.0) && shines != vec3(0.0)) {  // a lamp
        return vec4(hazy(shines, from_eye), 0.0);
    }
    vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    flat_side *= dot(flat_side, from_eye) > 0.0 ? -1.0 : 1.0;  // it looks towards the eye, or it would not be seen
    vec3 leaning = upright_side();
    const float even = bent(surface.w, bend(leaning)), rough = with_relief(leaning, even);
    const vec3 colour = surface.rgb * texture(pictures, vec3(on_image, layer)).rgb;
    under_varnish = over.y > 0.0;
    vec3 light = light_from(colour, vec2(rough, own.w), leaning, flat_side, from_eye, 1.0, true, shines);
    if (over.w > 0.0 && over.x > 0.0) {  // a leaf: what shines on its back comes out in front in its own colour
        const vec3 behind = -upright_side();
        const float leans = dot(frame.to_sun.xyz, behind);
        const vec3 sun = leans > 0.0 ? frame.sun_light.rgb * (leans * sun_arrives(from_eye, -flat_side, behind, true)) : vec3(0.0);
        light = light * (1.0 - 0.5 * over.x) + over.x * colour * (sun + light_around_on(from_eye, -flat_side, behind) * arrived.x);
    }
    if (over.y > 0.0) {
        light = varnished(light, upright_side(), flat_side);
    }
    return vec4(hazy(light, from_eye), note);
}

// The card mixes: this times a, and what lies behind times 1 - a. What is mirrored must not grow fainter by that, so it is divided by a before.
vec4 colour_of_glass() {
    vec3 flat_side = normalize(cross(dFdx(from_eye), dFdy(from_eye)));
    flat_side *= dot(flat_side, from_eye) > 0.0 ? -1.0 : 1.0;
    vec3 leaning = normalize(normal);
    const float even = bent(surface.w, bend(leaning)), rough = with_relief(leaning, even), across = max(dot(leaning, -normalize(from_eye)), 1e-4);
    const vec4 picture = texture(pictures, vec3(on_image, layer));
    const vec3 colour = surface.rgb * picture.rgb;
    const float clear = 1.0 - (1.0 - over.x) * picture.a;
    vec3 mirrored, inside;
    back_from_around(vec3(1.0), vec2(rough, 0.0), across, mirrored, inside);
    // Of the light that gets in, `clear` goes on, and the rest comes back in the colour of the glass.
    const float passes = clear * inside.x, a = max(1.0 - passes, 1.0 / 64.0);
    const vec3 light = light_from(colour * (1.0 - clear), vec2(rough, own.w), leaning, flat_side, from_eye, 1.0, true, own.rgb * frame.sun_light.w);
    return vec4(hazy(light / a, from_eye), a);
}
