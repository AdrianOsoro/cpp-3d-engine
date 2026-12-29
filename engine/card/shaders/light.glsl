// The light on a face. It only puts together what the other files work out; software_painter.cpp does the same sums, and card_test
// compares the two.
#include "cubes.glsl"
#include "sky.glsl"
#include "clouds.glsl"
#include "water.glsl"

// `corners`: how much of the sky's light reaches this point, 1 in the open. The sun's light does not care about corners.
vec3 light_on(vec3 colour, uint side, vec3 from_eye, float corners) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    const float sun = max(0.0, dot(frame.to_sun.xyz, outward));
    vec3 light = frame.sun_light.rgb * sun + frame.sky_light[side].rgb * corners;
    const float far = length(from_eye);
    if (far < 200.0) {
        // Each block a little lighter or darker, so that near ones can be told apart.
        const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
        light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
    }
    return colour * light;
}

// All that a program for blocks has to do: the light that comes from a point of a block, and how much of what lies behind it is hidden.
// Far away everything is drawn as if it hid all behind it, so there `opacity` is 1; water has to look the same on both sides of that border.
vec4 seen(vec4 material, float opacity, uint side, vec3 from_eye, float corners) {
    const int kind = kind_of(material);
    vec4 light = vec4(material.rgb * frame.sun_light.w, opacity);
    if (kind == kWater) {
        light = water(material.rgb, side, from_eye, opacity);
    } else if (kind != kGlows) {
        light.rgb = light_on(material.rgb, side, from_eye, corners);
        if (kind == kPane) {
            light = pane(light.rgb, side, from_eye, opacity);
        }
    }
    return vec4(hazy(light.rgb, from_eye), light.a);
}
