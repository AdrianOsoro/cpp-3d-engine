// How a surface throws light back: blocks, models and shapes all ask here. view/surface.cpp does the same sums, says why, and is tested
// against the exact ones. `look`: x how rough it is, y how much of it is metal. All directions have the length 1 and point away from the surface.
// Needs sky.glsl and clouds.glsl.
layout(set = 2, binding = 7) uniform sampler2D mirrored_clouds;  // the cloud map, smaller, and in ever smaller sizes

float flatter(float cosine) {
    const float x = 1.0 - cosine, x2 = x * x;
    return x2 * x2 * x;
}

// x: of light that comes evenly from everywhere, how much white metal mirrors to the eye at once. y: how much of that is there only because
// it is seen at a flat angle. `across`: the cosine between the normal and the eye.
const mat4 kWhole = mat4(1.0154, 0.3398, -0.9329, 0.5002,  -1.0969, 2.4084, 0.6143, -0.9277,  2.6224, -11.7796, 9.6130, -3.0182,  -1.6427, 7.5484, -7.8906, 2.9254);
const mat4 kFlat = mat4(1.1612, -5.5075, 8.4124, -4.0897,  -2.9664, 21.0692, -41.7911, 24.1210,  2.3025, -28.2860, 68.8705, -44.0395,  -0.4341, 12.6181, -35.7285, 24.3113);
vec2 mirrored_at_once(float rough, float across) {
    const vec4 r = vec4(1.0, rough, rough * rough, rough * rough * rough), c = vec4(1.0, across, across * across, across * across * across);
    const float whole = clamp(dot(kWhole * r, c), 0.2, 1.0);
    return vec2(whole, clamp(dot(kFlat * r, c), 0.0, whole));
}
#ifdef MAPPED
// What is no metal mirrors so much of each colour straight on, and w along the surface. Materials with maps say it; 0.04 and 1 for all others, and for varnish.
const vec4 kAsGlass = vec4(vec3(0.04), 1.0);
vec4 mirrors_so = kAsGlass;
#define STRAIGHT_ON mirrors_so.rgb
#define ALONG_IT(metal) mix(mirrors_so.w, 1.0, metal)
#define OF_FLAT(part, metal) (ALONG_IT(metal) * (part))
#define GOES_IN(rough) goes_in(rough)
// Here 4 in 100 may be 100 in 100, so what goes from one tiny mirror to the next counts as well: or the surface would give back more than it gets.
float by_varnish(vec2 at_once) {
    const float most = max(mirrors_so.r, max(mirrors_so.g, mirrors_so.b));
    return min((most * (at_once.x - at_once.y) + mirrors_so.w * at_once.y) * (1.0 + most * (1.0 / at_once.x - 1.0)), 1.0);
}
// What goes in on average: of by_varnish() over all directions. view/surface.cpp says where the numbers are from.
float goes_in(float rough) {
    const float most = max(mirrors_so.r, max(mirrors_so.g, mirrors_so.b)), flat_part = 0.0508 - 0.0486 * rough, both = 0.0007 + 0.0073 * rough;
    const float straight = 0.9059 + rough * (0.5794 + rough * (-1.7515 + rough * 0.6665)), again = 1.0 - straight - flat_part - both;
    return max(1.0 - most * (straight + most * again) - mirrors_so.w * (flat_part + most * both), 0.05);
}
#else
#define STRAIGHT_ON vec3(0.04)
#define ALONG_IT(metal) 1.0
#define OF_FLAT(part, metal) part
#define GOES_IN(rough) (0.91 + 0.072 * rough)
float by_varnish(vec2 at_once) { return 0.04 * (at_once.x - at_once.y) + at_once.y; }
#endif

#ifdef PANE
// A pane has two surfaces. The second sends back a part of what the first let in, and that leaves through the first or goes round again: of R that one surface
// mirrors, a pane mirrors R + (1 - R)^2 R / (1 - R^2) = 2 R / (1 + R), and (1 - R) / (1 + R) goes through. What lies on it as varnish has only one.
bool both_surfaces = true;
vec3 by_pane(vec3 once) { return both_surfaces ? 2.0 / (1.0 + once) : vec3(1.0); }  // so many times as much as one surface
float into_pane(float once) { return both_surfaces ? 1.0 / (1.0 + once) : 1.0; }
#endif

// The part of the sun's light that goes on to the eye, for each colour. `sun_light` is what a white, dull face straight before the sun shows.
vec3 back_from_sun(vec3 colour, vec2 look, vec3 normal, vec3 to_eye, vec3 to_sun) {
    const float along = dot(normal, to_sun), across = max(dot(normal, to_eye), 1e-4);
    if (along <= 0.0) {
        return vec3(0.0);
    }
    const float even = max(look.x, 0.06), a = even * even;
    const vec3 half_way = normalize(to_eye + to_sun), side = cross(normal, half_way);
    const float h = a * dot(normal, half_way), spread = a / (dot(side, side) + h * h);
    const float hidden = 0.5 / (along * sqrt(across * across * (1.0 - a * a) + a * a) + across * sqrt(along * along * (1.0 - a * a) + a * a));
    const vec2 to_eye_at_once = mirrored_at_once(even, across);
    const vec3 straight = mix(STRAIGHT_ON, colour, look.y), again = 1.0 + straight * (1.0 / to_eye_at_once.x - 1.0);
    vec3 mirrored = (straight + (ALONG_IT(look.y) - straight) * flatter(max(dot(half_way, to_sun), 0.0))) * again * (spread * spread * hidden);
    float passes = (1.0 - by_varnish(to_eye_at_once)) * (1.0 - by_varnish(mirrored_at_once(even, along))) / GOES_IN(even);
#ifdef PANE
    mirrored *= by_pane((straight * (to_eye_at_once.x - to_eye_at_once.y) + OF_FLAT(to_eye_at_once.y, look.y)) * again);
    passes *= into_pane(by_varnish(to_eye_at_once));
#endif
    return along * ((1.0 - look.y) * passes * colour + mirrored);
}

// What a surface does with light that comes evenly from everywhere: the part that is mirrored to the eye, and the part that comes from inside.
void back_from_around(vec3 colour, vec2 look, float across, out vec3 mirrored, out vec3 inside) {
    const vec2 at_once = mirrored_at_once(max(look.x, 0.06), across);
    const vec3 straight = mix(STRAIGHT_ON, colour, look.y);
    mirrored = (straight * (at_once.x - at_once.y) + OF_FLAT(at_once.y, look.y)) * (1.0 + straight * (1.0 / at_once.x - 1.0));
    inside = colour * ((1.0 - look.y) * (1.0 - by_varnish(at_once)));
#ifdef PANE
    mirrored *= by_pane(mirrored);
    inside *= into_pane(by_varnish(at_once));
#endif
}

// The sky's light on a face that looks anywhere: the light on the three sides nearest to it, by how far it turns to each. The squares
// add up to 1, so a face that looks straight to one side gets exactly that side's.
vec3 sky_light_on(vec3 normal) {
    const vec3 share = normal * normal;
    return frame.sky_light[normal.x >= 0.0 ? 0 : 1].rgb * share.x + frame.sky_light[normal.y >= 0.0 ? 2 : 3].rgb * share.y + frame.sky_light[normal.z >= 0.0 ? 4 : 5].rgb * share.z;
}

// What a surface sees in the direction in which it mirrors: the sky above, land below, the more blurred the rougher it is. As soft_sky_towards().
vec3 mirrored_from(vec3 direction, float rough) {
    const float at = min(rough, 1.0) * float(kSoftSkies + 1);
    const int low = min(int(at), kSoftSkies);
    const vec3 before = low == 0 ? mix(frame.sky_light[3].rgb, sky_towards(direction), smoothstep(-0.02, 0.02, direction.y)) : soft_sky(direction, low);
    const vec3 clear = mix(before, low == kSoftSkies ? sky_light_on(direction) : soft_sky(direction, low + 1), at - float(low));
    // Dull surfaces take light from half the sky at once. That light knows no clouds, so they leave the mirrored part as well.
    const float share = 1.0 - smoothstep(0.55, 0.85, rough);
    if (share == 0.0) {
        return clear;
    }
    // The map is 180 degrees wide. Where a blurred look reaches over the horizon, some clouds are left.
    const float spread = rough * rough, blur = log2(1.0 + 2.0 * spread / 3.14159 * float(textureSize(mirrored_clouds, 0).x));
    return behind_cloud(cloud_at(mirrored_clouds, direction, blur) * (smoothstep(-spread, 0.02 + spread, direction.y) * share), clear);
}
