#include "engine/view/tone.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace engine {

namespace {

constexpr std::array<Vec3, 3> kMix{{{0.8423642F, 0.0784229F, 0.0792129F}, {0.0423298F, 0.8785011F, 0.0791691F}, {0.0423777F, 0.0784373F, 0.8791850F}}};
constexpr std::array<Vec3, 3> kApart{{{1.1970423F, -0.0980173F, -0.0990250F}, {-0.0529041F, 1.1518605F, -0.0989564F}, {-0.0529789F, -0.0980398F, 1.1510187F}}};
constexpr std::array<Vec3, 3> kStrong{{{1.2954636F, -0.1874084F, -0.1080552F}, {-0.0794774F, 1.1874572F, -0.1079798F}, {-0.0795597F, -0.1874332F, 1.2669928F}}};
constexpr std::array<Vec3, 3> kLessStrong{{{0.7851129F, 0.1363117F, 0.0785754F}, {0.0578089F, 0.8636556F, 0.0785355F}, {0.0578524F, 0.1363249F, 0.8058227F}}};
constexpr float kDarkest = -12.4739312F, kStops = 15.0F, kOpen = 1.2F;
constexpr float kSlope = 2.5454545F, kScreen = 2.4F, kKeepsHue = 0.6F;
constexpr float kMiddleAcross = 0.6666667F, kMiddleUp = 0.4894371F;
struct End {
    float room, bend;
};
constexpr End kLow{0.5475486F, 1.5F}, kHigh{0.6392457F, 2};

Vec3 turned(const std::array<Vec3, 3>& by, Vec3 v) { return {dot(by[0], v), dot(by[1], v), dot(by[2], v)}; }
float least(Vec3 v) { return std::min({v.x, v.y, v.z}); }
float most(Vec3 v) { return std::max({v.x, v.y, v.z}); }

template <typename Change>
Vec3 each(Vec3 v, Change change) {
    return {change(v.x), change(v.y), change(v.z)};
}

float film(float x) {
    const float way = kSlope * (x - kMiddleAcross);
    const End& end = way > 0 ? kHigh : kLow;
    return kMiddleUp + way / std::pow(1 + std::pow(std::abs(way) / end.room, end.bend), 1 / end.bend);
}

float film_back(float y) {
    const float way = y - kMiddleUp;
    const End& end = way > 0 ? kHigh : kLow;
    return kMiddleAcross + way / std::pow(std::max(1 - std::pow(std::abs(way) / end.room, end.bend), 1e-6F), 1 / end.bend) / kSlope;
}

float to_srgb(float light) { return light > 0.0031308F ? 1.055F * std::pow(light, 1 / 2.4F) - 0.055F : light * 12.92F; }
float from_srgb(float shown) { return shown > 0.04045F ? std::pow((shown + 0.055F) / 1.055F, 2.4F) : shown / 12.92F; }
float cut(float l) { return std::clamp(l, 0.0F, 1.0F); }

Vec3 on_film(Vec3 light) {
    const Vec3 bent = each(turned(kMix, light), [](float l) { return std::pow(std::max(film(cut((std::log2(std::max(l, 1e-10F)) - kDarkest) / kStops)), 0.0F), kScreen); });
    const Vec3 made = each(turned(kStrong, bent), cut);
    const float low = least(light), wide = most(light) - low;
    if (wide <= 1e-6F) {
        return made;
    }
    const Vec3 true_hue = each(light, [&](float l) { return least(made) + (l - low) / wide * (most(made) - least(made)); });
    return made * (1 - kKeepsHue) + true_hue * kKeepsHue;
}

}  // namespace

Vec3 to_screen(Vec3 light, float exposure) { return each(exposure < 0 ? each(light * -exposure, cut) : on_film(light * (exposure * kOpen)), to_srgb); }

Vec3 to_light(Vec3 shown, float exposure) {
    const Vec3 wanted = each(shown, from_srgb);
    if (exposure < 0) {
        return wanted * (-1 / exposure);
    }
    Vec3 aim = wanted, light;
    for (int i = 0; i < 6; ++i) {
        light = turned(kApart, each(turned(kLessStrong, aim), [](float l) { return std::exp2(film_back(std::pow(std::max(l, 0.0F), 1 / kScreen)) * kStops + kDarkest); }));
        aim = each(aim + wanted - on_film(light), cut);
    }
    return light * (1 / (exposure * kOpen));
}

}  // namespace engine
