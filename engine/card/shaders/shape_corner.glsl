// A corner of a shape as the picture sees it. Used by shape.vert and shape_moves.vert, after shape.glsl.
#include "on_picture.glsl"
#ifdef MAPPED
#include "mapped_corner.glsl"
#endif

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 surface;
layout(location = 2) out vec3 normal;
layout(location = 3) flat out vec4 own;
layout(location = 4) out vec2 on_image;
layout(location = 5) flat out uint layer;
layout(location = 7) out vec4 along;  // where the picture's right is; w: see ShapeCorner
layout(location = 8) flat out vec4 over;
#ifdef MAPPED  // see mapped_colour.glsl
layout(location = 9) out vec4 on_others;
layout(location = 10) out vec4 on_more;
layout(location = 11) flat out vec4 more;
layout(location = 12) out vec4 tint;
layout(location = 13) flat out vec4 mirrors;
#endif

vec3 level_colour(uint level) {  // for a look at the levels of detail, see CardLook::show_levels
    return level == 0u ? vec3(0.9) : clamp(abs(fract(vec3(0.0, 0.67, 0.33) + 0.33 - 0.08 * float(level - 1u)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

invariant gl_Position;  // two programs of the card draw what has holes, and have to agree to the last bit

void put_corner() {
    const ShapeCorner corner = corners[gl_VertexIndex];
    const ShapeThing thing = things[first.x + gl_InstanceIndex];
    from_eye = place_in(thing, corner.at.xyz) + shift.xyz;
    const Surface made = surfaces[thing.made.x];
    surface = made.surface;
    if (thing.made.y != 0u) {
        surface.rgb = level_colour(thing.made.y - 1u);
    }
    own = made.own;
    over = made.over;
#ifdef MAPPED
    const Maps maps = all_maps[thing.made.x];
    surface.w = maps.look.x;
    own = vec4(maps.glows.rgb, maps.look.y);
    over.w = maps.there.y;
    const vec2 one = corner.normal.zw, two = second_place();
    on_image = place_on(kOnColour, thing.made.x, one, two);
    on_others = vec4(place_on(kOnNormals, thing.made.x, one, two), place_on(kOnRoughMetal, thing.made.x, one, two));
    on_more = vec4(place_on(kOnShade, thing.made.x, one, two), place_on(kOnGlow, thing.made.x, one, two));
    more = vec4(maps.look.zw, maps.there.x, maps.glows.w + 2.0 * maps.there.w + 4.0 * maps.there.z);
    tint = own_colour();
    mirrors = maps.mirrors;
#else
    on_image = corner.normal.zw;
#endif
    layer = first.y;
    // A shape that is stretched leans its surface the other way round, so normals do not turn as places do. These cross products are
    // right for both, but for the length, which the next program makes 1.
    const vec3 upright = vec3(corner.at.w, corner.normal.xy), a = thing.rows[0].xyz, b = thing.rows[1].xyz, c = thing.rows[2].xyz;
    normal = normalize(vec3(dot(cross(b, c), upright), dot(cross(c, a), upright), dot(cross(a, b), upright)));
    along = vec4(dot(a, corner.along.xyz), dot(b, corner.along.xyz), dot(c, corner.along.xyz), corner.along.w);
    gl_Position = on_picture(from_eye);
}
