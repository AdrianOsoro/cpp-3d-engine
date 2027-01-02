// How a surface throws light back: blocks, models and shapes all ask here. view/surface.cpp does the same sums, says why, and is tested
// against the exact ones. `look`: x how rough it is, y how much of it is metal. All directions have the length 1 and point away from the surface.
// Needs sky.glsl and clouds.glsl.
layout(set = 2, binding = 7) uniform sampler2D mirrored_clouds;  // the cloud map, smaller, and in ever smaller sizes

float flatter(float cosine) {
    const float x = 1.0 - cosine, x2 = x * x;
    return x2 * x2 * x;
}

// Of light that comes evenly from everywhere, what white metal mirrors to the eye at once: see mirror_table() in view/surface.hpp. x: what it does not mirror,
// y: the part that is there only because of the flat angle, z and w: both on average over all directions. `across`: the cosine between the normal and the eye.
const float kSmoothest = 0.06, kMirrorTable = 32.0;
vec4 mirrored_at_once(float rough, float across) {
    const vec2 at = vec2(0.0, kSkyTable.y + 3.0 * kSoftSky.y) + 0.5 + vec2(sqrt(clamp(across, 0.0, 1.0)), clamp(rough, kSmoothest, 1.0)) * (kMirrorTable - 1.0);
    return textureLod(sky_table, at / vec2(textureSize(sky_table, 0)), 0.0);
}

// What is no metal mirrors so much of each colour straight on, and w along the surface. Materials with maps say it; 0.04 and 1 for all others, and for varnish.
const vec4 kAsGlass = vec4(vec3(0.04), 1.0);
#ifdef MAPPED
vec4 mirrors_so = kAsGlass;
#else
const vec4 mirrors_so = kAsGlass;
#endif

// Light that one tiny mirror throws to the next comes out in all directions alike. So much of what is lost at once comes back.
vec3 comes_back(vec3 straight, float ends, float lost_mean) {
    const vec3 mean = (20.0 * straight + ends) / 21.0;
    return mean * mean * (1.0 - lost_mean) / (1.0 - mean * lost_mean);
}
// Of light from everywhere, all that goes to the eye without having been inside.
vec3 mirrored_in_all(vec3 straight, float ends, vec3 back, vec2 at_once) { return straight * (1.0 - at_once.x - at_once.y) + ends * at_once.y + back * at_once.x; }

// What does not go in, of any colour: else what is mirrored in one colour would come out in another.
struct Inside {
    float most, back;
};
Inside inside_of(vec4 at_once) {
    const float most = max(mirrors_so.r, max(mirrors_so.g, mirrors_so.b));
    return Inside(most, comes_back(vec3(most), mirrors_so.w, at_once.z).x);
}
float goes_in(Inside way, vec2 at_once) { return 1.0 - mirrored_in_all(vec3(way.most), mirrors_so.w, vec3(way.back), at_once).x; }

#ifdef PANE
// A pane has two surfaces. The second sends back a part of what the first let in, and that leaves through the first or goes round again: of R that one surface
// mirrors, a pane mirrors R + (1 - R)^2 R / (1 - R^2) = 2 R / (1 + R), and (1 - R) / (1 + R) goes through. What lies on it as varnish has only one.
// Metal has only one too, for nothing gets through to another.
bool both_surfaces = true;
float goes_through = 0.0;  // of the light that gets into the glass. The rest comes back in its colour. hidden_by_pane() says it
vec3 by_second(vec3 once) { return both_surfaces ? (1.0 - once) / (1.0 + once) : vec3(0.0); }  // what it adds, as a part of what the first mirrors
float into_pane(float once) { return (both_surfaces ? 1.0 / (1.0 + once) : 1.0) * (1.0 - goes_through); }
#endif

// How many of the tiny mirrors send light from there to the eye, and how many of them are seen. It is to be taken times what each mirrors, and the cosine to the light.
float by_tiny_mirrors(float rough, vec3 normal, vec3 half_way, float across, float along) {
    const float a = rough * rough, h = a * dot(normal, half_way);
    const vec3 side = cross(normal, half_way);
    const float spread = a / (dot(side, side) + h * h);
    return spread * spread * 0.5 / (along * sqrt(across * across * (1.0 - a * a) + a * a) + across * sqrt(along * along * (1.0 - a * a) + a * a));
}

// Clear varnish alone, as it mirrors a lamp. `varnish`: where it looks, and how rough it is. Like back_from_sun() of something black.
float back_from_varnish(vec4 varnish, vec3 to_eye, vec3 to_light) {
    const float along = dot(varnish.xyz, to_light);
    if (along <= 0.0) {
        return 0.0;
    }
    const vec3 half_way = normalize(to_eye + to_light);
    return along * mix(flatter(max(dot(half_way, to_light), 0.0)), 1.0, kAsGlass.r) * by_tiny_mirrors(max(varnish.w, kSmoothest), varnish.xyz, half_way, max(dot(varnish.xyz, to_eye), 1e-4), along);
}

// The part of the sun's light that goes on to the eye, for each colour. `sun_light` is what a white, dull face straight before the sun shows.
// `at_once`: for the eye. The same for all lights, so it is read only once.
vec3 back_from_sun(vec3 colour, vec2 look, vec4 at_once, vec3 normal, vec3 to_eye, vec3 to_sun) {
    const float along = dot(normal, to_sun), across = max(dot(normal, to_eye), 1e-4);
    if (along <= 0.0) {
        return vec3(0.0);
    }
    const float even = max(look.x, kSmoothest);
    const vec3 half_way = normalize(to_eye + to_sun);
    const vec4 from_sun = mirrored_at_once(even, along);
    const vec3 straight = mix(mirrors_so.rgb, colour, look.y);
    const float ends = mix(mirrors_so.w, 1.0, look.y);
    const vec3 back = comes_back(straight, ends, at_once.z);
    const float flat_part = flatter(max(dot(half_way, to_sun), 0.0)), turned = by_tiny_mirrors(even, normal, half_way, across, along), again = at_once.x * from_sun.x / max(at_once.z, 1e-6);
    vec3 mirrored = (straight + (ends - straight) * flat_part) * turned + back * again;
    const Inside way = inside_of(at_once);
    const float to_the_eye = goes_in(way, at_once.xy);
    float passes = to_the_eye * goes_in(way, from_sun.xy) / max(goes_in(way, at_once.zw), 1e-4);
#ifdef PANE
    const vec3 back_of_glass = comes_back(mirrors_so.rgb, mirrors_so.w, at_once.z);
    mirrored += (1.0 - look.y) * by_second(mirrored_in_all(mirrors_so.rgb, mirrors_so.w, back_of_glass, at_once.xy)) * ((mirrors_so.rgb + (mirrors_so.w - mirrors_so.rgb) * flat_part) * turned + back_of_glass * again);
    passes *= into_pane(1.0 - to_the_eye);
#endif
    return along * ((1.0 - look.y) * passes * colour + mirrored);
}

// What a surface does with light that comes evenly from everywhere: the part that is mirrored to the eye, and the part that comes from inside.
void back_from_around(vec3 colour, vec2 look, vec4 at_once, out vec3 mirrored, out vec3 inside) {
    const vec3 straight = mix(mirrors_so.rgb, colour, look.y);
    const float ends = mix(mirrors_so.w, 1.0, look.y), into = goes_in(inside_of(at_once), at_once.xy);
    mirrored = mirrored_in_all(straight, ends, comes_back(straight, ends, at_once.z), at_once.xy);
    inside = colour * ((1.0 - look.y) * into);
#ifdef PANE
    const vec3 of_glass = mirrored_in_all(mirrors_so.rgb, mirrors_so.w, comes_back(mirrors_so.rgb, mirrors_so.w, at_once.z), at_once.xy);
    mirrored += (1.0 - look.y) * of_glass * by_second(of_glass);
    inside *= into_pane(1.0 - into);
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
