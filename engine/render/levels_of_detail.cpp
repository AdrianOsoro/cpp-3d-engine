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

bool order_is_seen(const ShapeMaterial& material) { return material.clear > 0 || (material.maps && material.maps->alpha == SurfaceAlpha::mixed); }

std::vector<ShapeLevels> levels_of(std::span<const PartOfThing> parts, Jobs* jobs) {
    std::vector<const Shape*> shapes;
    std::vector<float> shines;
    for (const PartOfThing& part : parts) {
        shapes.push_back(part.shape), shines.push_back(part.shine);
    }
    std::vector<ShapeLevels> out(shapes.size());
    std::vector<SimplerThing> made = simpler_levels(shapes, {.shines = shines}, jobs);
    if (made.empty()) {
        return out;
    }
    Vec3 low, high;
    bool any = false;
    for (const Shape* const shape : shapes) {
        for (const ShapeCorner& corner : shape->corners) {
            const Vec3 at = corner.at;
            low = any ? Vec3{std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)} : at;
            high = any ? Vec3{std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)} : at;
            any = true;
        }
    }
    made.resize(std::min(made.size(), kMostLevels));
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        out[i].middle = (low + high) * 0.5F, out[i].half = (high - low) * 0.5F;
    }
    for (SimplerThing& level : made) {
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            ShapeLevels& to = out[i];
            const SimplerShape& one = level.shapes[i];
            const auto first = static_cast<std::uint32_t>(to.triangles.size());
            if (parts[i].keeps_order) {
                std::ranges::transform(one.shape.triangles, std::back_inserter(to.triangles), [&](std::uint32_t corner) { return one.from[corner]; });
            } else if (!one.shape.triangles.empty()) {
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
    std::vector<PartOfThing> parts;
    for (const ShapePart& part : model.parts) {
        const ShapeMaterial& material = model.materials[part.material];
        parts.push_back({.shape = &part.shape, .shine = shine_of(material), .keeps_order = order_is_seen(material)});
    }
    std::vector<ShapeLevels> made = levels_of(parts, &jobs);
    for (std::size_t i = 0; i < made.size(); ++i) {
        model.parts[i].levels = std::move(made[i]);
    }
}

void order_triangles(ShapeModel& model) {
    std::vector<std::vector<ShapePiece>> pieces(model.parts.size());
    for (const ShapeMesh& mesh : model.meshes) {
        std::ranges::for_each(mesh.pieces, [&](const ShapePiece& piece) { pieces[piece.part].push_back(piece); });
    }
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        Shape& shape = model.parts[i].shape;
        if (order_is_seen(model.materials[model.parts[i].material])) {
            continue;
        }
        if (pieces[i].empty()) {
            pieces[i].push_back({.part = static_cast<std::uint32_t>(i), .corner = 0, .corners = static_cast<std::uint32_t>(shape.corners.size()), .triangle = 0, .triangles = static_cast<std::uint32_t>(shape.triangles.size())});
        }
        for (const ShapePiece& piece : pieces[i]) {
            const std::span<std::uint32_t> triangles = std::span(shape.triangles).subspan(piece.triangle, piece.triangles);
            const std::span<const ShapeCorner> corners = std::span(shape.corners).subspan(piece.corner, piece.corners);
            Shape alone{.corners = {corners.begin(), corners.end()}, .triangles = {triangles.begin(), triangles.end()}};
            std::ranges::for_each(alone.triangles, [&](std::uint32_t& corner) { corner -= piece.corner; });
            const OrderedShape ordered = in_cache_order(alone);
            std::ranges::transform(ordered.shape.triangles, triangles.begin(), [&](std::uint32_t corner) { return ordered.from[corner] + piece.corner; });
        }
    }
}

}  // namespace engine
