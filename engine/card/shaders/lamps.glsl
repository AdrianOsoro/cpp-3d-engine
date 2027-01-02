// The light of lamps near a point. view/lamps.cpp has the same sums, and fills in which lamps reach which part of the view. Needs `frame` and
// surface.glsl and shadow.glsl. LAMPS_AT says where the two lists stand.
layout(std430, set = 2, binding = LAMPS_AT) readonly buffer LampLists { uvec2 lamp_boxes[16 * 9 * 24]; uint lamp_lists[]; };  // a box: from where in the lists, how many
layout(std430, set = 2, binding = LAMPS_AT + 1) readonly buffer Lamps { vec4 lamps[]; };  // two each: from the eye, and how far it reaches; its light, and 0 or what lamp_arrives() wants to know

vec3 lamps_on_varnish = vec3(0.0);  // what varnish mirrors of the lamps that the two functions below have met
#ifdef VARNISH
vec4 varnish = vec4(0.0);  // where it looks, and how rough it is. Only looked at under_varnish
float mirrored_by_varnish(vec3 to_eye, vec3 to_light) { return under_varnish && frame.sky_light[0].w != 0.0 ? back_from_varnish(varnish, to_eye, to_light) : 0.0; }
#else
float mirrored_by_varnish(vec3 to_eye, vec3 to_light) { return 0.0; }
#endif

// As in view/lamps.cpp.
float lamp_left(float metres, float reach) {
    const float close = metres / reach, window = max(1.0 - close * close * close * close, 0.0);
    return window * window / max(metres * metres, 0.01);
}

#ifdef TAKES_SURROUNDINGS
// There the lists of the view do not hold. So Lamps::send() puts the numbers of the few nearest lamps behind them: shown.w says where, shown.z how many. old_eye
// goes from where the picture is taken to the eye, from where lamps are counted.
vec3 light_of_lamps(vec3 colour, vec2 look, vec4 at_once, vec3 normal, vec3 from_eye) { return vec3(0.0); }
vec3 light_of_shadowed_lamps(vec3 colour, vec2 look, vec4 at_once, vec3 normal, vec3 side, vec3 from_eye) {
    vec3 sum = vec3(0.0);
    const vec3 to_eye = -normalize(from_eye);
    for (uint i = 0u; i < uint(frame.shown.z); ++i) {
        const uint lamp = 2u * lamp_lists[uint(frame.shown.w) + i];
        const vec4 where = lamps[lamp], light = lamps[lamp + 1u];
        const vec3 way = where.xyz + frame.old_eye.xyz - from_eye;
        const float metres = length(way);
        if (metres < where.w && metres >= 1e-4) {
            const vec3 back = light.rgb * back_from_sun(colour, look, at_once, normal, to_eye, way / metres) * lamp_left(metres, where.w);
            const vec3 shines = light.rgb * (mirrored_by_varnish(to_eye, way / metres) * lamp_left(metres, where.w));
            const float arrives = light.w == 0.0 || (back == vec3(0.0) && shines == vec3(0.0)) ? 1.0 : lamp_arrives(-way, side, light.w, where.w);
            sum += back * arrives, lamps_on_varnish += shines * arrives;
        }
    }
    return sum;
}
#else
vec3 light_of_lamps(vec3 colour, vec2 look, vec4 at_once, vec3 normal, vec3 from_eye) {
    vec3 sum = vec3(0.0);
    if (frame.shown.z == 0.0) {  // there are none
        return sum;
    }
    const float depth = max(dot(from_eye, frame.forward.xyz), 1e-3);
    const int layer = depth < 1.0 ? 0 : min(1 + int(log2(depth) * (22.0 / log2(400.0))), 23);
    const vec2 part = vec2(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w) / depth;
    const ivec2 at = clamp(ivec2(floor((part * 0.5 + 0.5) * vec2(16.0, 9.0))), ivec2(0), ivec2(15, 8));
    const uvec2 box = lamp_boxes[(layer * 9 + at.y) * 16 + at.x];
    const vec3 to_eye = -normalize(from_eye);
    for (uint i = 0u; i < box.y; ++i) {
        const uint lamp = 2u * lamp_lists[box.x + i];
        const vec4 where = lamps[lamp];
        const vec3 way = where.xyz - from_eye;
        const float metres = length(way);
        if (metres < where.w && metres >= 1e-4) {
            const vec3 light = lamps[lamp + 1u].rgb * lamp_left(metres, where.w);
            sum += light * back_from_sun(colour, look, at_once, normal, to_eye, way / metres);
            lamps_on_varnish += light * mirrored_by_varnish(to_eye, way / metres);
        }
    }
    return sum;
}

// The same of the few lamps with shadows, which come last in the buffer and are in no list. It is a function of its own to be called last of
// all, when next to nothing has to be kept: called in the midst of the rest it took 96 registers instead of 80, and as those decide how many
// pixels the card works on at once, a thousand lamps without shadows became 19 % dearer; so it is 5 %.
vec3 light_of_shadowed_lamps(vec3 colour, vec2 look, vec4 at_once, vec3 normal, vec3 side, vec3 from_eye) {
    vec3 sum = vec3(0.0);
    if (frame.clouds_see.w == 0.0) {
        return sum;
    }
    const vec3 to_eye = -normalize(from_eye);
    for (uint left = uint(frame.clouds_see.w); left > 0u; --left) {
        const uint lamp = 2u * (uint(frame.shown.z) - left);
        const vec4 where = lamps[lamp];
        const vec3 way = where.xyz - from_eye;
        const float metres = length(way);
        if (metres < where.w && metres >= 1e-4) {
            const vec4 light = lamps[lamp + 1u];
            const float left = lamp_left(metres, where.w);
            const vec3 back = light.rgb * back_from_sun(colour, look, at_once, normal, to_eye, way / metres) * left;
            const float shines = mirrored_by_varnish(to_eye, way / metres) * left;
            if (back != vec3(0.0) || shines > 0.0) {
                const float arrives = lamp_arrives(-way, side, light.w, where.w);
                sum += back * arrives;
                lamps_on_varnish += light.rgb * (shines * arrives);
            }
        }
    }
    return sum;
}
#endif
