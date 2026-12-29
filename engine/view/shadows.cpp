#include "engine/view/shadows.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

namespace {
constexpr float kHighest = 2000;  // metres towards the sun: a tower of 300 m when the sun is 9 degrees high
}

bool ShadowView::needs(Vec3 low, Vec3 high) const {
    const Vec3 centre = (low + high) * 0.5F - middle, half = (high - low) * 0.5F;
    const auto reach = [&](Vec3 axis) { return std::abs(axis.x) * half.x + std::abs(axis.y) * half.y + std::abs(axis.z) * half.z; };
    const float towards = dot(centre, to_sun), depth = reach(to_sun);
    return std::abs(dot(centre, right)) <= half_width + reach(right) && std::abs(dot(centre, up)) <= half_width + reach(up) && towards + depth >= -2 * half_width && towards - depth <= highest;
}

std::array<ShadowView, kShadowMaps> shadow_views(const Camera& camera, Vec3 to_sun, int size) {
    std::array<ShadowView, kShadowMaps> views;
    const Vec3 right = unit(cross(std::abs(to_sun.y) > 0.99F ? Vec3{0, 0, 1} : Vec3{0, 1, 0}, to_sun)), up = cross(to_sun, right);
    const float slope = camera.half_width * camera.half_width + camera.half_height * camera.half_height;
    float from = camera.nearest;
    for (std::size_t i = 0; i < views.size(); ++i) {
        // The smallest ball round what the eye sees between two distances. It does not depend on where the eye looks.
        const float to = kShadowReach[i], ahead = std::min(to, (from + to) / 2 * (1 + slope));
        const float radius = std::max(std::hypot(to - ahead, to * std::sqrt(slope)), std::hypot(ahead - from, from * std::sqrt(slope)));
        ShadowView& view = views[i];
        view.right = right;
        view.up = up;
        view.to_sun = to_sun;
        view.texel = 2 * radius / static_cast<float>(size - 4);  // a little rim for looking at the texels beside a point
        view.half_width = view.texel * static_cast<float>(size) / 2;
        view.highest = kHighest;
        // To a whole texel, in doubles: the eye may be hundreds of kilometres from the middle of the world.
        const auto snapped = [&](Vec3 axis) {
            const double place = camera.eye.x * static_cast<double>(axis.x) + camera.eye.y * static_cast<double>(axis.y) + camera.eye.z * static_cast<double>(axis.z);
            const double wanted = place + static_cast<double>(dot(camera.forward, axis) * ahead), texel = view.texel;
            return static_cast<float>(std::floor(wanted / texel) * texel - place);
        };
        view.middle = right * snapped(right) + up * snapped(up) + to_sun * (dot(camera.forward, to_sun) * ahead);
        from = to;
    }
    return views;
}

}  // namespace engine
