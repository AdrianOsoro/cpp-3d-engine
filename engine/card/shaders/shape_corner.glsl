// A corner of a shape as the picture sees it. Used by shape.vert and shape_moves.vert, after shape.glsl.
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 surface;
layout(location = 2) out vec3 normal;
layout(location = 3) flat out vec4 own;
layout(location = 4) out vec2 on_image;
layout(location = 5) flat out uint layer;
layout(location = 7) out vec4 along;  // where the picture's right is; w: see ShapeCorner
layout(location = 8) flat out vec4 over;

invariant gl_Position;  // two programs of the card draw what has holes, and have to agree to the last bit

void put_corner() {
    const ShapeCorner corner = corners[gl_VertexIndex];
    const ShapeThing thing = things[first.x + gl_InstanceIndex];
    from_eye = place_in(thing, corner.at.xyz) + shift.xyz;
    const Surface made = surfaces[thing.made.x];
    surface = made.surface;
    own = made.own;
    over = made.over;
    on_image = corner.normal.zw;
    layer = first.y;
    // A shape that is stretched leans its surface the other way round, so normals do not turn as places do. These cross products are
    // right for both, but for the length, which the next program makes 1.
    const vec3 upright = vec3(corner.at.w, corner.normal.xy), a = thing.rows[0].xyz, b = thing.rows[1].xyz, c = thing.rows[2].xyz;
    normal = normalize(vec3(dot(cross(b, c), upright), dot(cross(c, a), upright), dot(cross(a, b), upright)));
    along = vec4(dot(a, corner.along.xyz), dot(b, corner.along.xyz), dot(c, corner.along.xyz), corner.along.w);
    gl_Position = on_picture(from_eye);
}
