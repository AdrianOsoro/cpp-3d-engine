#version 450
// Smoke, fire and sparks: see view/puff.hpp. Each is a ball whose surface is pushed in and out by noise, so that it looks like a heap of lumps. The
// seams between the lumps are thinner, darker, and hotter: that alone makes a ball of fire out of it.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "puff.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "sky.glsl"
layout(set = 2, binding = 1) uniform sampler2D depths;  // of the finished scene
layout(set = 2, binding = 2) uniform sampler3D noise;   // see puff_noise()
layout(std430, set = 2, binding = 3) readonly buffer Puffs { Puff puffs[]; };
layout(set = 3, binding = 1) uniform Hows { vec4 how; };  // see puff.vert

layout(location = 0) in vec3 from_eye;
layout(location = 1) in vec2 on_disc;
layout(location = 2) flat in uint number;
layout(location = 3) in float sunny;
layout(location = 0) out vec4 colour;  // the light it adds, and how much it hides

vec3 glow_of(float kelvin) {
    if (kelvin <= 900.0) {
        return vec3(0.0);
    }
    const float kFull = 1.9;
    return kFull * (1.0 - exp(-vec3(1.0, 1.48 * exp(-2573.0 / kelvin), 3.1 * exp(-7355.0 / kelvin)) * (16.0 / kFull * pow((kelvin - 900.0) / 1500.0, 2.5))));
}

// 0 in the seams, 1 on the lumps: large ones, and smaller ones on them. Mostly about a half.
float lumps_at(vec3 at) {
    const float wide = texture(noise, at * 0.2).g;
    at += wide * 0.35;
    return texture(noise, at * 0.27).r * 0.62 + texture(noise, at.zxy * 0.61).r * 0.30 + (wide - 0.5) * 0.25;
}
float fine_lumps_at(vec3 at) { return texture(noise, at.yzx * 1.43).r - 0.45; }

vec4 smoke(Puff puff) {
    const float across = dot(on_disc, on_disc);
    if (across >= 1.0) {
        discard;
    }
    const float size = puff.place.w, half_way = sqrt(1.0 - across);
    vec3 right, up;
    puff_axes(puff.place.xyz, right, up);
    const vec3 ahead = normalize(from_eye);
    const vec3 outward = right * on_disc.x + up * on_disc.y - ahead * half_way;  // on the ball, as the world sees it: so it does not turn with the eye
    // How much of the way through the ball is free of what stands in it, and lies before the eye.
    const float middle = dot(puff.place.xyz + (right * on_disc.x + up * on_disc.y) * size, frame.forward.xyz), deep = half_way * size;
    float back = middle + deep;
    if (how.x > 0.0) {
        const float behind = texelFetch(depths, ivec2(gl_FragCoord.xy), 0).r;
        back = behind > 0.0 ? min(back, frame.forward.w / behind) : back;
    }
    const float open = clamp((back - max(middle - deep, frame.forward.w)) / max(2.0 * deep, 1e-4), 0.0, 1.0);
    if (open <= 0.0) {
        discard;
    }
    const float ragged = puff.shape.x;
    // The noise is asked on a flatter ball: on a round one it would be drawn out into rings where that turns away from the eye.
    const vec3 at = (outward + ahead * half_way * 0.65) * 1.9 + vec3(puff.shape.y, puff.shape.y * 0.37 - puff.shape.z, puff.shape.y * 1.71);
    const float lumps = lumps_at(at), fine = fine_lumps_at(at), heap = lumps + fine * 0.22;
    // Near the rim the lumps decide where it ends.
    const float inside = ragged > 0.0 ? smoothstep(0.0, mix(0.7, 0.35, smoothstep(500.0, 1300.0, puff.colour.w)), half_way * (1.0 + 0.25 * ragged) - ragged * (1.3 - 1.75 * heap)) : pow(1.0 - across, 2.5);
    const float hides = 1.0 - exp(-puff.streak.w * inside * open * (1.0 - ragged * 0.35 + ragged * heap * 0.7));
    if (hides < 0.003) {
        discard;
    }
    // Light from the sun: on the side towards it, and less where a lump stands before this place.
    const vec3 to_sun = frame.to_sun.xyz;
    const float before = max(lumps_at(at + to_sun * 0.33) - lumps, 0.0);
    const float faces = 0.5 + 0.5 * dot(outward, to_sun);
    const float sun = 1.25 * faces * faces * exp(-4.5 * before * ragged) * (0.35 + 1.1 * heap) * sunny;
    const float around = 0.3 + 0.85 * heap;
    const vec3 sky = mix(frame.sky_light[3].rgb, frame.sky_light[2].rgb, 0.5 + 0.5 * outward.y) * around;
    const float hot = puff.colour.w * mix(1.0, clamp(1.22 - 0.75 * heap, 0.55, 1.15), min(ragged * 1.4, 1.0));
    const vec3 light = puff.colour.rgb * (frame.sun_light.rgb * sun + sky) + glow_of(hot);
    return vec4(light, hides);
}

vec4 streak(Puff puff) {
    const float across = min(abs(on_disc.x), 1.0), along = min(abs(on_disc.y), 1.0);  // at the rim a pixel's middle may lie outside
    float hides = (1.0 - across * across) * (1.0 - along * along);
    if (how.x > 0.0) {
        const float behind = texelFetch(depths, ivec2(gl_FragCoord.xy), 0).r;
        hides *= behind * dot(from_eye, frame.forward.xyz) > frame.forward.w ? 0.0 : 1.0;
    }
    hides *= min(puff.place.w / (how.y * length(from_eye)), 1.0);
    return vec4(glow_of(puff.colour.w), hides);
}

void main() {
    const Puff puff = puffs[number];
    const vec4 seen = puff.streak.xyz != vec3(0.0) ? streak(puff) : smoke(puff);
    colour = vec4(hazy(seen.rgb, from_eye) * seen.a, seen.a);
}
