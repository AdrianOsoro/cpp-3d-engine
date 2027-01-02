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

constexpr float kSolid = 0.25F;  // of its box. A ball fills half of it; walls a tenth as thick as the room between them, less than this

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

std::vector<CardCorner> for_card(std::span<const ShapeCorner> corners) {
    std::vector<CardCorner> out(corners.size());
    std::ranges::transform(corners, out.begin(), card_corner);
    return out;
}

}  // namespace

ShapeHandle Shapes::keep(const Shape& shape, const ShapeLevels& levels) {
    must_fit(shape), must_fit(levels, shape.corners.size());
    Kept kept;
    if (!shape.triangles.empty()) {
        const std::vector<CardCorner> corners = for_card(shape.corners);
        const auto bytes = std::as_bytes(std::span(corners));
        // What bends is read by another program, from the beginning of its buffer.
        kept.corners = std::make_shared<const ShapeRoom::Lot>(shape.skin.empty() ? corner_room_.keep(bytes) : ShapeRoom::Lot(filled(device_, "corners of a shape that bends", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, bytes), static_cast<std::uint32_t>(corners.size())));
        if (!shape.skin.empty()) {
            kept.skin = Skins::keep(device_, shape);
        }
        std::vector<std::uint32_t> triangles;
        if (!levels.empty()) {
            triangles = shape.triangles;
            triangles.insert(triangles.end(), levels.triangles.begin(), levels.triangles.end());
            kept.levels = levels.levels;
            std::ranges::for_each(kept.levels, [&](ShapeLevel& one) { one.first += static_cast<std::uint32_t>(shape.triangles.size()); });
            kept.middle = levels.middle, kept.half = levels.half;
        }
        kept.indices = index_room_.keep(std::as_bytes(std::span(levels.empty() ? shape.triangles : triangles)));
        if (!shape.extra.empty()) {
            kept.extra = extra_room_.keep(std::as_bytes(std::span(shape.extra)));
        }
        kept.count = static_cast<std::uint32_t>(shape.triangles.size());
        kept.many = shape.corners.size();
        std::tie(kept.low, kept.high) = box_round(shape.corners);
        kept.around = ball_round(shape.corners, kept.low, kept.high);
        static_assert(kMostLevels < 32);  // one bit each in `closed`, and one for the shape itself
        const std::vector<Vec3> places = places_of(shape.corners);
        kept.closed = is_closed(places, shape.triangles) ? 1U : 0U;
        kept.solid = filled(places, shape.triangles) > kSolid;
        for (std::size_t i = 0; i < levels.levels.size(); ++i) {
            kept.closed |= is_closed(places, std::span(levels.triangles).subspan(levels.levels[i].first, levels.levels[i].count)) ? 2U << i : 0U;
        }
        if (kept.is_closed(0) && shape.skin.empty()) {
            kept.triangles = shape.triangles;
        }
        kept.bytes = std::span(corners).size_bytes() + std::span(shape.triangles).size_bytes() + std::span(levels.triangles).size_bytes() + std::span(shape.skin).size_bytes() + std::span(shape.extra).size_bytes();
    }
    const std::size_t bytes = kept.bytes;
    const ShapeHandle out = kept_.add(std::move(kept));
    bytes_ += bytes;
    return out;
}

// The card may still be drawing with it: SDL keeps its memory until the last picture that uses it is finished.
void Shapes::forget(ShapeHandle shape) {
    const Kept* const kept = kept_.find(shape);
    bytes_ -= kept != nullptr ? kept->bytes : 0;
    ENGINE_SHOULD(kept_.remove(shape));
    corner_room_.tidy(), index_room_.tidy(), extra_room_.tidy();
}

void Shapes::change(ShapeHandle shape, std::span<const ShapeCorner> corners) {
    Kept* const kept = kept_.find(shape);
    if (!ENGINE_SHOULD(kept != nullptr && kept->many == corners.size() && !kept->skin.corners) || corners.empty()) {
        return;
    }
    kept->next = for_card(corners);
    std::tie(kept->low, kept->high) = box_round(corners);
    kept->around = ball_round(corners, kept->low, kept->high);
    if (!kept->triangles.empty()) {
        kept->places.resize(corners.size());
        std::ranges::transform(corners, kept->places.begin(), &ShapeCorner::at);
    }
    ++kept->changes;
}

void Shapes::look_whether_closed(ShapeHandle shape) {
    if (Kept* const kept = kept_.find(shape); kept != nullptr && !kept->places.empty()) {
        kept->closed = is_closed(kept->places, kept->triangles) ? 1U : 0U;  // the levels hold no longer, see has_levels()
        kept->solid = filled(kept->places, kept->triangles) > kSolid;
        kept->places.clear();
    }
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
        kept->older.push_back(std::make_shared<const ShapeRoom::Lot>(make_buffer(device_, "corners of a shape that changes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size), static_cast<std::uint32_t>(kept->many)));
        kept->bytes += size, bytes_ += size;  // one more place where its corners may lie
        free = std::prev(kept->older.end());
    }
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, kept->way.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, kept->way.get());
    std::swap(kept->corners, *free);
    if ((*free)->shared()) {  // from now on it has buffers of its own, for what goes there takes other memory while the card still draws with the old
        kept->older.erase(free);
        kept->bytes -= size, bytes_ -= size;
    }
    const CopyPass pass(buffer, "send the corners of a shape");
    const SDL_GPUTransferBufferLocation from{kept->way.get(), 0};
    const SDL_GPUBufferRegion to{kept->corners->buffer(), 0, size};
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
