// Shapes on the card: what is kept of each, and how new corners get there. How they are drawn is in shapes.cpp.
#include "engine/card/shapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <tuple>
#include <utility>

#include "engine/base/must.hpp"

namespace engine {

namespace {

Caster ball_round(std::span<const ShapeCorner> corners, Vec3 low, Vec3 high) {
    Caster around{.middle = (low + high) * 0.5F, .radius = 0};
    for (const ShapeCorner& corner : corners) {
        const Vec3 way = corner.at - around.middle;
        around.radius = std::max(around.radius, std::sqrt(dot(way, way)));
    }
    return around;
}

std::pair<Vec3, Vec3> box_round(std::span<const ShapeCorner> corners) {
    Vec3 low = corners[0].at, high = low;
    for (const ShapeCorner& corner : corners) {
        low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
        high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
    }
    return {low, high};
}

}  // namespace

ShapeHandle Shapes::keep(const Shape& shape) {
    must_fit(shape);
    Kept kept;
    if (!shape.triangles.empty()) {
        kept.corners = std::make_shared<const CardBuffer>(filled(device_, "corners of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | (shape.skin.empty() ? 0U : SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ), std::as_bytes(std::span(shape.corners))));
        if (!shape.skin.empty()) {
            kept.skin = Skins::keep(device_, shape);
        }
        kept.indices = filled(device_, "triangles of a shape", SDL_GPU_BUFFERUSAGE_INDEX, std::as_bytes(std::span(shape.triangles)));
        if (!shape.extra.empty()) {
            kept.extra = filled(device_, "extras of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(shape.extra)));
        }
        kept.count = static_cast<std::uint32_t>(shape.triangles.size());
        kept.many = shape.corners.size();
        std::tie(kept.low, kept.high) = box_round(shape.corners);
        kept.around = ball_round(shape.corners, kept.low, kept.high);
        kept.closed = is_closed(shape.corners, shape.triangles);
        if (kept.closed && shape.skin.empty()) {
            kept.triangles = shape.triangles;
        }
    }
    return kept_.add(std::move(kept));
}

// The card may still be drawing with it: SDL keeps its memory until the last picture that uses it is finished.
void Shapes::forget(ShapeHandle shape) { ENGINE_SHOULD(kept_.remove(shape)); }

void Shapes::change(ShapeHandle shape, std::span<const ShapeCorner> corners) {
    Kept* const kept = kept_.find(shape);
    if (!ENGINE_SHOULD(kept != nullptr && kept->many == corners.size() && !kept->skin.corners) || corners.empty()) {
        return;
    }
    kept->next.assign(corners.begin(), corners.end());
    std::tie(kept->low, kept->high) = box_round(corners);
    kept->around = ball_round(corners, kept->low, kept->high);
    kept->closed = !kept->triangles.empty() && is_closed(corners, kept->triangles);
    ++kept->changes;
}

// The new corners go where old ones lay that no view needs any more. Not where the last ones lie, for the card may still be drawing with them. With one
// view, or several that are drawn in turns, two places are enough.
void Shapes::send_changes(SDL_GPUCommandBuffer* buffer, ShapeHandle shape) {
    Kept* const kept = kept_.find(shape);
    if (kept == nullptr || kept->next.empty() || std::ranges::contains(sent_, shape)) {
        return;
    }
    const auto bytes = std::as_bytes(std::span(kept->next));
    const auto size = static_cast<std::uint32_t>(bytes.size());
    auto free = std::ranges::find_if(kept->older, [](const Corners& one) { return one.use_count() == 1; });
    if (free == kept->older.end()) {
        if (!kept->way) {
            kept->way = make_transfer(device_, "corners on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size);
        }
        kept->older.push_back(std::make_shared<const CardBuffer>(make_buffer(device_, "corners of a shape that changes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size)));
        free = std::prev(kept->older.end());
    }
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, kept->way.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, kept->way.get());
    std::swap(kept->corners, *free);
    const CopyPass pass(buffer, "send the corners of a shape");
    const SDL_GPUTransferBufferLocation from{kept->way.get(), 0};
    const SDL_GPUBufferRegion to{kept->corners->get(), 0, size};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    sent_.push_back(shape);
}

void Shapes::handed_in() {
    for (const ShapeHandle shape : sent_) {
        if (Kept* const kept = kept_.find(shape)) {
            kept->next.clear();
        }
    }
    sent_.clear();
}

}  // namespace engine
