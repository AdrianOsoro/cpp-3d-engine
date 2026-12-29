#version 450
// Draws the map of the clouds, see clouds.glsl. For each point of the sky a ray goes up through the layer in which clouds are, and
// adds up what the drops send towards us.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "cubes.glsl"
#include "clouds.glsl"

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 made;

const float kEarth = 6360000.0, kLow = 1300.0, kHigh = 2500.0;  // metres
const int kLightSteps = 6;
const float kThick = 0.018;  // how much light a metre of dense cloud takes

float chance(ivec3 p) { return float(mix_up(p) & 0xffffu) / 65535.0; }

// A smooth hilly land in three dimensions, 0 to 1, with a hill or a valley about every metre.
float hills(vec3 p) {
    const ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    const vec4 low = vec4(chance(i), chance(i + ivec3(1, 0, 0)), chance(i + ivec3(0, 1, 0)), chance(i + ivec3(1, 1, 0)));
    const vec4 high = vec4(chance(i + ivec3(0, 0, 1)), chance(i + ivec3(1, 0, 1)), chance(i + ivec3(0, 1, 1)), chance(i + ivec3(1, 1, 1)));
    const vec4 near = mix(low, high, f.z);
    return mix(mix(near.x, near.y, f.x), mix(near.z, near.w, f.x), f.y);
}

// Folded in the middle, hills become round heads with sharp creases between them, as clouds have.
float heads(vec3 p, int octaves) {
    float sum = 0.0, most = 0.0, weight = 0.5;
    for (int i = 0; i < octaves; ++i) {
        sum += abs(hills(p) * 2.0 - 1.0) * weight;
        most += weight;
        weight *= 0.5;
        p = p * 2.13 + vec3(17.3, 5.1, 31.7);  // not exactly 2, or the grids would lie on top of one another
    }
    return sum / most;
}

// How dense the cloud is here, 0 to 1. Flat below, where the air becomes moist enough, and heaped above.
float dense(vec3 p, float height, int octaves) {
    const float up = (height - kLow) / (kHigh - kLow);
    if (up <= 0.0 || up >= 1.0) {
        return 0.0;
    }
    // Large patches say where there are clouds at all, and how high they grow.
    // Three sizes, each bent by the next larger one: with one size alone the clouds would stand in rows like trees in an orchard.
    const float wide = hills(vec3(p.xz / 7100.0, 1.3));
    const vec2 bent = p.xz + 2400.0 * vec2(wide, hills(vec3(p.zx / 5300.0, 6.1)));
    const float where = wide * 0.40 + hills(vec3(bent / 2300.0, 3.7)) * 0.40 + hills(vec3(bent / 800.0, 8.2)) * 0.26;
    const float grown = smoothstep(0.52, 0.80, where);
    const float shape = grown * smoothstep(0.0, 0.07, up) * (1.0 - smoothstep(0.35 * grown, 0.35 + 0.65 * grown, up));
    if (shape <= 0.0) {
        return 0.0;
    }
    return clamp((shape - 0.62 * (1.0 - heads(p / 420.0, octaves))) * 3.0, 0.0, 1.0);
}

float height_of(vec3 p) { return p.y + dot(p.xz, p.xz) / (2.0 * kEarth); }  // the earth falls away in the distance

// Along a direction that rises by `up`: how far it is to a height above the round earth.
float way_to(float height, float up) { return 2.0 * height / (up + sqrt(up * up + 2.0 * height / kEarth)); }

void main() {
    if (dot(at, at) > 1.01) {  // the corners outside the round map
        made = vec4(0.0);
        return;
    }
    const vec3 direction = direction_at(at * 0.5 + 0.5);
    const vec3 to_sun = frame.to_sun.xyz;
    // Just above the horizon the way through the layer is 50 km long. There the steps are longer, because the slowest ray decides how
    // long the card is busy with a piece; haze hides nearly all of what is that far away.
    const float from = way_to(kLow, direction.y), to = way_to(kHigh, direction.y), way = to - from;
    const float step = max(clamp(way / 60.0, 16.0, 45.0), way / 180.0);
    // Drops send light on in nearly all directions after it has met many of them, but thin edges near the sun shine.
    const float towards = dot(direction, to_sun);
    const float shine = 0.85 + 0.9 * pow(max(towards, 0.0), 24.0);
    float t = from + step * chance(ivec3(gl_FragCoord.xy, 7));  // begin anywhere within the first step, or the steps show as rings
    float passes = 1.0, sun = 0.0, sky = 0.0;
    for (; t < to && passes > 0.01; t += step) {
        const vec3 p = direction * t;
        const float height = height_of(p), here = dense(p, height, t < 9000.0 ? 5 : 3);
        if (here <= 0.0) {
            continue;
        }
        float above = 0.0, stride = 35.0;  // cloud between here and the sun, looked at in ever longer steps
        vec3 q = p;
        for (int j = 0; j < kLightSteps; ++j) {
            q += to_sun * stride;
            above += dense(q, height_of(q), 3) * stride;
            stride *= 1.6;
        }
        // Light that goes straight, and light that has been thrown about and reaches much deeper.
        const float arrives = 0.6 * exp(-kThick * above) + 0.4 * exp(-0.18 * kThick * above);
        const float taken = passes * (1.0 - exp(-kThick * here * step));
        sun += taken * arrives * shine;
        sky += taken * mix(0.45, 1.0, (height - kLow) / (kHigh - kLow));  // the lower side sees less of the sky
        passes -= taken;
    }
    // A veil of ice very high up, combed by the wind.
    const vec2 ice = direction.xz * way_to(9000.0, direction.y) / 1000.0;
    const vec2 combed = vec2(dot(ice, vec2(0.80, 0.60)) / 9.0, dot(ice, vec2(-0.60, 0.80)) / 1.6);
    const float bent = hills(vec3(combed * 0.6, 1.0)) * 2.5;
    const float threads = heads(vec3(combed.x, combed.y + bent, 0.0), 5) * hills(vec3(ice / 14.0, 5.0));
    const float veil = 0.35 * smoothstep(0.22, 0.70, threads) * passes;
    sun += veil * 0.8;
    sky += veil;
    // Far clouds disappear in the air before them.
    const float clear = exp(-from / 26000.0);
    made = vec4(sun * 0.5, sky * 0.5, 0.0, 1.0 - passes + veil) * clear;
}
