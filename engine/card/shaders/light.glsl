// The light on a face. It only puts together what the other files work out; software_painter.cpp does the same sums, and card_test
// compares the two.
//
// Where its pictures lie, the same for the land, models and shapes: 0 the sky, 1 and 2 shadows, 3 levels of the cells, 4 to 7 what mirrors. 8 and 9 are for
// what lies on the surface itself. Then come these, and after all pictures the buffers, of which the lamps are the first two. kPicturesOfLit in
// painter_parts.hpp is how many there are.
#ifdef TAKES_SURROUNDINGS  // the picture of the surroundings is being taken, so nobody can look into it
#define PROBES_AT 10
#define MAPS_AT 11
#else
#define SURROUNDINGS_AT 10
#define PROBES_AT 11
#define MAPS_AT 12
#endif
#ifdef MAPPED  // three more pictures of the surface itself, see mapped_colour.glsl
#define LAMPS_AT (MAPS_AT + 3)
#else
#define LAMPS_AT MAPS_AT
#endif
#include "cubes.glsl"
#include "sky.glsl"
#include "clouds.glsl"
#include "shadow.glsl"
#include "surface.glsl"
bool under_varnish = false;  // then the varnish mirrors what the picture shows, and what lies below only the light round it: following that way twice costs twice
#include "lamps.glsl"
#include "around.glsl"
#include "cell_light.glsl"
#include "thrown_back.glsl"
#include "mirror.glsl"
#include "surroundings.glsl"
#include "probes.glsl"

const float kTooRough = 0.55, kStillClear = 0.35;
// How much of the light that light_from() returned came from around, and how much corners left of that. Whoever changes that light changes this too.
vec3 from_around = vec3(0.0);
float in_corners = 1.0;
// For the fourth number of the light, see around.glsl. `light`: as it reaches the eye, with the air before it.
float note_beside(vec3 light, vec3 from_eye) { return note_of(light, from_around * through_air(from_eye), in_corners); }
float sunlit = 0.0;            // how much of the sun arrived there
vec2 arrived = vec2(1.0, 0.0);  // and of the light from around, see reaches()

// `corners`: how much of the light from around (the sky, and what stands before it) reaches this point, 1 in the open. The sun's light
// does not care about corners. `shines`: light of its own.
// `side`: where the flat face itself looks, which is not `normal` on something that only seems round.
// Returns the light that goes on to the eye; surface.cpp has the same as thrown_back().
// The glitter of the sun on a wet road goes to the eye, and not to what mirrors the road; and few looks that meet it make a soft mirror grainy. So nothing
// counts there for more than what is white and lit by the sun. When that is gone it says nothing, and a lamp may be four times as bright as what the eye shows as
// white. `day`: 1 until the sun is a degree above the horizon. Exposure is that of the day: an eye that has opened in a dark room shows either as brighter still.
vec3 without_glitter(vec3 light) {
    const vec3 bright = vec3(0.2126, 0.7152, 0.0722);
    const float sun = dot(frame.sun_light.rgb, bright), exposure = max(abs(frame.shown.x), 1e-6), day = frame.sky_light[0].w == 0.0 ? 1.0 : smoothstep(0.1, 0.6, sun * exposure);
    const float most = mix(4.0 / exposure, sun, day);
    return light * min(1.0, most / max(dot(light, bright), 1e-6));
}

vec3 light_from(vec3 colour, vec2 look, vec3 normal, vec3 side, vec3 from_eye, float corners, bool of_model, vec3 shines) {
    const vec3 to_eye = -normalize(from_eye);
    const float across = max(dot(normal, to_eye), 1e-4);
    const vec4 at_once = mirrored_at_once(look.x, across);
    vec3 sun = vec3(0.0);
    if (dot(frame.to_sun.xyz, normal) > 0.0) {  // a face turned away from the sun has none of its light to lose
        sunlit = sun_arrives(from_eye, side, normal, of_model);
        if (sunlit > 0.0) {  // in a shadow it is not worked out at all
            sun = back_from_sun(colour, look, at_once, normal, to_eye, frame.to_sun.xyz) * sunlit;
        }
    }
    vec3 mirrored, inside;
    back_from_around(colour, look, at_once, mirrored, inside);
    const vec2 arrives = reaches(from_eye, side, normal);
    arrived = arrives;
    const vec3 bounced = normal * (2.0 * across) - to_eye;
    // Rough things mirror so softly that the sky's light from that side does as well.
    vec4 found = vec4(0.0);
    // What is rough and hardly mirrors is not worth the search: the light from all around stands for it. A puddle always is.
    const float worth = mix(1.0, smoothstep(0.025, 0.05, max(mirrored.x, max(mirrored.y, mirrored.z))), smoothstep(0.2, 0.35, look.x));
    if (look.x < kTooRough && worth > 0.0 && !under_varnish) {
        found = mirrored_in_picture(from_eye, side, bounced, look.x * look.x);
        found.a *= clamp((kTooRough - look.x) / 0.15, 0.0, 1.0) * worth;
        found.rgb = mix(found.rgb, without_glitter(found.rgb), smoothstep(0.1, 0.25, look.x)) * found.a;
    }
    found = shared_by_four(found, look.x * look.x * smoothstep(0.15, 0.45, across));  // at the rim of a ball the four lie partly beside it
    const vec3 not_found = mirrored * (1.0 - found.a);
    // What is dull mirrors only what the probes know, and then nobody needs to look for more.
    const float dull = frame.probes_low.w != 0.0 ? smoothstep(kStillClear, 0.75, look.x) : 0.0;
    vec3 seen = dull < 1.0 ? mirrored_here(from_eye, bounced, look.x) : vec3(0.0);
    if (frame.probes_low.w != 0.0 && look.x > kStillClear) {  // what is rough mirrors nearly half of all that is round it, and that is what the probes know
        seen = mix(seen, light_around_on(from_eye, side, bounced), dull);
    }
    const vec3 around = (light_around_on(from_eye, side, normal) * inside + seen * not_found) * arrives.x + frame.cells_glow.rgb * arrives.y * (inside + not_found);
    const vec3 of_around = around * with_light_thrown_back(corners, colour);
    vec3 all = frame.sun_light.rgb * sun + of_around + light_of_lamps(colour, look, at_once, normal, from_eye) + shines + found.rgb * mirrored;
    all += light_of_shadowed_lamps(colour, look, at_once, normal, side, from_eye);  // last: see there
    from_around = of_around, in_corners = corners;
    return all;
}

// A face of a block. `apart`: near ones are to be told apart.
// `normal`: which way it leans there, see relief.glsl.
vec3 outward_of(uint side) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    return outward;
}
vec3 lit_face(vec3 colour, vec2 look, vec3 normal, uint side, vec3 from_eye, float corners, bool apart) {  // without the air before it
    const vec3 outward = outward_of(side);
    const float far = length(from_eye);
    if (apart && far < 200.0) {
        // Each block is painted a little lighter or darker. What it mirrors stays as it is, but for metal, which mirrors in its own colour. Not where a pattern makes one surface of them.
        const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
        colour = min(colour * (1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0)), vec3(1.0));
    }
    return light_from(colour, look, normal, outward, from_eye, corners, false, vec3(0.0));
}
vec3 lit(vec3 colour, vec2 look, vec3 normal, uint side, vec3 from_eye, float corners, bool apart) { return hazy(lit_face(colour, look, normal, side, from_eye, corners, apart), from_eye); }
vec3 lit(vec3 colour, vec2 look, uint side, vec3 from_eye, float corners) { return lit(colour, look, outward_of(side), side, from_eye, corners, true); }
