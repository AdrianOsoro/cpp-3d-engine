#include "engine/view/lamps.hpp"

#include <algorithm>
#include <cmath>

#include "engine/view/surface.hpp"

namespace engine {

namespace {

constexpr float kNearest = 0.1F;  // metres: closer than this no lamp gets brighter

int layer_of(float depth) {
    static const float kLayers = static_cast<float>(LampGrid::kDeep - 2) / std::log2(LampGrid::kLast / LampGrid::kFirst);
    return depth < LampGrid::kFirst ? 0 : std::min(1 + static_cast<int>(std::log2(depth / LampGrid::kFirst) * kLayers), LampGrid::kDeep - 1);
}
float begins(int layer) {
    return layer == 0 ? 0 : LampGrid::kFirst * std::pow(LampGrid::kLast / LampGrid::kFirst, static_cast<float>(layer - 1) / static_cast<float>(LampGrid::kDeep - 2));
}
int column(float part, int many) { return std::clamp(static_cast<int>(std::floor((part * 0.5F + 0.5F) * static_cast<float>(many))), 0, many - 1); }

// Which columns the part of a ball from `near` to `far` deep can lie in. `half`: of the picture, one metre deep. False: beside the picture.
bool columns(float middle, float round, float near, float far, float half, int many, int& first, int& last) {
    const float low = middle - round, high = middle + round;
    const float left = low / ((low < 0 ? near : far) * half), right = high / ((high < 0 ? far : near) * half);
    if (left > 1 || right < -1) {
        return false;
    }
    first = column(std::max(left, -1.0F), many);
    last = column(std::min(right, 1.0F), many);
    return true;
}

template <typename Do>
void each_box(const Camera& camera, const Lamp& lamp, Do&& use) {
    const Vec3 at = lamp.at - camera.eye;
    const float reach = lamp.reach * 1.001F + 0.01F;  // the card's sums are not the same to the last bit
    const float across = dot(at, camera.right), up = dot(at, camera.up), depth = dot(at, camera.forward);
    if (!(lamp.reach > 0) || depth + reach <= 0) {
        return;
    }
    for (int layer = layer_of(std::max(depth - reach, 0.0F)); layer <= layer_of(depth + reach); ++layer) {
        const float near = std::max({begins(layer), depth - reach, 1e-3F}), far = layer == LampGrid::kDeep - 1 ? depth + reach : std::min(begins(layer + 1), depth + reach);
        // The widest that the ball is in this layer.
        const float beside = std::max({near - depth, depth - far, 0.0F}), round = std::sqrt(std::max(reach * reach - beside * beside, 0.0F));
        int left = 0, right = 0, low = 0, high = 0;
        if (!columns(across, round, near, std::max(near, far), camera.half_width, LampGrid::kAcross, left, right) || !columns(up, round, near, std::max(near, far), camera.half_height, LampGrid::kHigh, low, high)) {
            continue;
        }
        for (int y = low; y <= high; ++y) {
            for (int x = left; x <= right; ++x) {
                use(static_cast<std::size_t>((layer * LampGrid::kHigh + y) * LampGrid::kAcross + x));
            }
        }
    }
}

}  // namespace

float lamp_left(float metres, float reach) {
    const float part = metres / reach, squared = part * part, window = std::max(1 - squared * squared, 0.0F);
    return window * window / std::max(metres * metres, kNearest * kNearest);
}

Vec3 lit_by(const Lamp& lamp, Vec3 at, const Material& material, Vec3 normal, Vec3 from_eye) {
    const Vec3 way = at - from_eye;
    const float metres = std::sqrt(dot(way, way));
    if (metres >= lamp.reach || metres < 1e-4F) {
        return {};
    }
    const Vec3 back = back_from_sun(material, normal, unit(from_eye * -1), way * (1 / metres)) * lamp_left(metres, lamp.reach);
    return {back.x * lamp.light.x, back.y * lamp.light.y, back.z * lamp.light.z};
}

void LampGrid::fill(const Camera& camera, std::span<const Lamp> lamps) {
    boxes_ = {};
    for (const Lamp& lamp : lamps) {
        each_box(camera, lamp, [&](std::size_t box) { ++boxes_[box].count; });
    }
    std::uint32_t sum = 0;
    for (List& box : boxes_) {
        box.from = sum;
        sum += box.count;
        box.count = 0;
    }
    lists_.resize(sum);
    for (std::uint32_t i = 0; i < lamps.size(); ++i) {
        each_box(camera, lamps[i], [&](std::size_t box) { lists_[boxes_[box].from + boxes_[box].count++] = i; });
    }
}

int LampGrid::box_of(const Camera& camera, Vec3 from_eye) {
    const float depth = std::max(dot(from_eye, camera.forward), 1e-3F);
    const int x = column(dot(from_eye, camera.right) / (depth * camera.half_width), kAcross), y = column(dot(from_eye, camera.up) / (depth * camera.half_height), kHigh);
    return (layer_of(depth) * kHigh + y) * kAcross + x;
}

}  // namespace engine
