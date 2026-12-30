// Where a point lies on a shadow map. Needs `frame`, whose "eye" is the middle of the map. The sun's rays are parallel: -1 to 1 across the
// map, and 0 to 1 from the sun's side to the far one. A lamp's spread from one point, which frame.forward.w < 0 says: then that is how near
// the map begins, and frame.to_sun.w how far it goes. See shadow.glsl.
vec4 onto_map(vec3 at) {
    const float right = dot(at, frame.right.xyz) / frame.right.w, up = -dot(at, frame.up.xyz) / frame.up.w, deep = dot(at, frame.forward.xyz);
    if (frame.forward.w < 0.0) {
        const float near = -frame.forward.w, far = frame.to_sun.w;
        return vec4(right, up, (deep - near) * far / (far - near), deep);
    }
    return vec4(right, up, deep / frame.forward.w * 0.5 + 0.5, 1.0);
}
