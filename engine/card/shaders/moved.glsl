// What a thing that moves writes beside its colour, for smooth_time.frag. Needs `frame`.
layout(set = 3, binding = 2) uniform Pasts { vec4 old_right, old_up, old_forward; };  // the camera of the picture before, as in Frame
layout(location = 4) in vec3 from_old_eye;
layout(location = 1) out vec4 moved;

// xy: from where it is on the picture to where it was, in widths and heights of the picture; z: 1 / metres then; w: 1, or 2 if there is no then
vec4 way_back(vec3 from_eye) {
    const float ahead = dot(from_old_eye, old_forward.xyz);
    if (ahead < old_forward.w) {
        return vec4(0.0, 0.0, 0.0, 2.0);
    }
    const vec2 now = vec2(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w) / dot(from_eye, frame.forward.xyz);
    const vec2 then = vec2(dot(from_old_eye, old_right.xyz) / old_right.w, dot(from_old_eye, old_up.xyz) / old_up.w) / ahead;
    return vec4((then - now) * vec2(0.5, -0.5), 1.0 / ahead, 1.0);
}
