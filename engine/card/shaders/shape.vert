#version 450
// Shapes of triangles. One draw call shows all things that have the same shape.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 surface;
layout(location = 2) out vec3 normal;
layout(location = 3) flat out vec4 own;
layout(location = 4) out vec2 on_picture;
layout(location = 5) flat out uint layer;

void main() {
    const ShapeCorner corner = corners[gl_VertexIndex];
    const ShapeThing thing = things[first.x + gl_InstanceIndex];
    from_eye = place_in(thing, corner.at.xyz);
    surface = thing.surface;
    own = thing.own;
    on_picture = corner.normal.zw;
    layer = first.y;
    // A shape that is stretched leans its surface the other way round, so normals do not turn as places do. These cross products are
    // right for both, but for the length, which the next program makes 1.
    const vec3 upright = vec3(corner.at.w, corner.normal.xy), a = thing.rows[0].xyz, b = thing.rows[1].xyz, c = thing.rows[2].xyz;
    normal = normalize(vec3(dot(cross(b, c), upright), dot(cross(c, a), upright), dot(cross(a, b), upright)));
    // Depth as in world.vert.
    gl_Position = vec4(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w, frame.forward.w, dot(from_eye, frame.forward.xyz));
}
