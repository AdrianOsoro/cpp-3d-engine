#include "engine/render/levels_of_detail.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "engine/render/cache_order.hpp"
#include "engine/render/simpler.hpp"

namespace engine {

float shine_of(const ShapeMaterial& material) {
    constexpr float kOfAMirror = 1.5F;  // tried on the doors of real cars, see SimplerRules
    const auto clear = [](float rough) { return (1 - std::clamp(rough, 0.0F, 1.0F)) * (1 - std::clamp(rough, 0.0F, 1.0F)); };
    return kOfAMirror * std::max(clear(material.rough), std::clamp(material.varnish, 0.0F, 1.0F) * clear(material.varnish_rough));
}

std::vector<ShapeLevels> levels_of(std::span<const Shape* const> shapes, std::span<const float> shines, Jobs* jobs) {
    std::vector<ShapeLevels> out(shapes.size());
    std::vector<SimplerThing> made = simpler_levels(shapes, {.shines = shines}, jobs);
    if (made.empty()) {
        return out;
    }
    Vec3 low, high;
    bool any = false;
    const auto each_corner = [&](const auto& see) {
        for (const Shape* const shape : shapes) {
            std::ranges::for_each(shape->corners, [&](const ShapeCorner& corner) { see(corner.at); });
        }
    };
    each_corner([&](Vec3 at) {
        low = any ? Vec3{std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)} : at;
        high = any ? Vec3{std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)} : at;
        any = true;
    });
    const Vec3 middle = (low + high) * 0.5F;
    float squared = 0;
    each_corner([&](Vec3 at) { squared = std::max(squared, dot(at - middle, at - middle)); });
    made.resize(std::min(made.size(), kMostLevels));
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        out[i].middle = middle, out[i].radius = std::sqrt(squared);
    }
    for (SimplerThing& level : made) {
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            ShapeLevels& to = out[i];
            const SimplerShape& one = level.shapes[i];
            const auto first = static_cast<std::uint32_t>(to.triangles.size());
            if (!one.shape.triangles.empty()) {
                const OrderedShape ordered = in_cache_order(one.shape);
                std::ranges::transform(ordered.shape.triangles, std::back_inserter(to.triangles), [&](std::uint32_t corner) { return one.from[ordered.from[corner]]; });
            }
            to.levels.push_back({.first = first, .count = static_cast<std::uint32_t>(to.triangles.size()) - first, .error = level.error, .seen = std::max(level.seen, to.levels.empty() ? 0 : to.levels.back().seen)});
        }
        level = {};  // a large car has a few hundred megabytes of them
    }
    return out;
}

void add_levels(ShapeModel& model, Jobs& jobs) {
    if (std::ranges::any_of(model.parts, [](const ShapePart& part) { return !part.levels.empty(); })) {
        return;
    }
    std::vector<const Shape*> shapes;
    std::vector<float> shines;
    for (const ShapePart& part : model.parts) {
        shapes.push_back(&part.shape), shines.push_back(shine_of(model.materials[part.material]));
    }
    std::vector<ShapeLevels> made = levels_of(shapes, shines, &jobs);
    for (std::size_t i = 0; i < made.size(); ++i) {
        model.parts[i].levels = std::move(made[i]);
    }
}

}  // namespace engine
