// What to draw: the columns in view, each as fine as its distance asks for. And what throws shadows.
#include <algorithm>
#include <cmath>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr int kCasterLevel = 2;  // cells of 4 m, for shadows that are only seen from far away. See WorldLoader::casters

}  // namespace

void WorldLoader::choose(const Camera& camera, std::vector<DrawItem>& items) {
    const Timed timed("choose what to draw");
    drawn_from_ = camera.eye;
    state_.gaps = state_.late = 0;
    drawn_.clear();
    each_root(camera.eye, rules_.view, [&](const Key& key) { walk(key, camera); });
    const float level = std::hypot(camera.forward.x, camera.forward.z);
    looks_ = level > 0.01F ? Vec3{camera.forward.x / level, 0, camera.forward.z / level} : Vec3{};
    std::ranges::sort(drawn_);
    found_.clear();
    for (const Key& key : drawn_) {
        if (!in_view(key, camera)) {
            continue;
        }
        const float cell = static_cast<float>(1 << key.level);
        const double width = width_of(key.level);
        const std::uint8_t skirts = skirts_of(key);
        for (const Piece& piece : columns_.at(key).pieces) {
            const Place corner{key.x * width, piece.y * width, key.z * width};
            const Vec3 low = corner - camera.eye, high = Place{corner.x + width, corner.y + width, corner.z + width} - camera.eye;
            if (camera.sees(low, high)) {
                const auto gap = [](float a, float b) { return std::max({a, -b, 0.0F}); };
                found_.push_back({std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z)), static_cast<std::uint32_t>(found_.size()), {piece.mesh, corner, cell, skirts}});
            }
        }
    }
    // Not stable_sort, which asks for memory in every frame.
    std::ranges::sort(found_, {}, [](const Found& found) { return std::pair(found.distance, found.order); });
    items.clear();
    for (const Found& found : found_) {
        items.push_back(found.item);
    }
}

// Finds the columns to draw: the coarsest one that is fine enough for its distance, or the finest that is there.
void WorldLoader::walk(const Key& key, const Camera& camera) {
    const double here = distance(key, camera.eye);
    if (!ready(key)) {
        state_.gaps += in_view(key, camera) ? 1 : 0;  // only a whole region: finer ones are looked at when all are ready
        return;
    }
    if (splits(key, here, 0)) {
        const auto parts = children(key);
        if (std::ranges::all_of(parts, [this](const Key& child) { return ready(child); })) {
            for (const Key& child : parts) {
                walk(child, camera);
            }
            return;
        }
        state_.late += in_view(key, camera) ? 1 : 0;
    }
    if (columns_.contains(key)) {
        drawn_.push_back(key);
    }
}

bool WorldLoader::ready(const Key& key) const {
    const auto region = regions_.find(region_of(key));
    if (region != regions_.end() && region->second.missing) {
        return true;  // there is nothing to wait for
    }
    const auto column = columns_.find(key);
    return column != columns_.end() && column->second.ready;
}

bool WorldLoader::in_view(const Key& key, const Camera& camera) const {
    constexpr double kLowest = -512, kHighest = 4096;
    const double width = width_of(key.level), x = key.x * width, z = key.z * width;
    return camera.sees(Place{x, kLowest, z} - camera.eye, Place{x + width, kHighest, z + width} - camera.eye);
}

std::uint8_t WorldLoader::skirts_of(const Key& key) const {
    std::uint8_t skirts = 0;
    for (const Side side : {Side::east, Side::west, Side::south, Side::north}) {
        const Int3 step = kSideSteps[index_of(side)];
        const bool same = std::ranges::binary_search(drawn_, Key{key.level, key.x + step.x, key.z + step.z});
        skirts |= static_cast<std::uint8_t>(same ? 0U : 1U << index_of(side));
    }
    return skirts;
}

bool WorldLoader::casters(double coarse_within, std::vector<DrawItem>& items, std::vector<DrawItem>& coarser) {
    constexpr double kStep = 8;  // metres. So far the eye may move before the coarser ones are chosen anew
    if (casters_for_ && casters_for_->mesh_changes == mesh_changes_ && casters_for_->coarse_within == coarse_within && casters_for_->drawn == drawn_ &&
        std::hypot(casters_for_->eye.x - drawn_from_.x, casters_for_->eye.y - drawn_from_.y, casters_for_->eye.z - drawn_from_.z) < kStep) {
        return false;
    }
    casters_for_ = {drawn_, mesh_changes_, coarse_within, drawn_from_};
    items.clear();
    coarser.clear();
    coarse_casters_.clear();
    const auto put = [&](const Key& key, std::uint8_t skirts, std::vector<DrawItem>& to) {
        const double width = width_of(key.level);
        for (const Piece& piece : columns_.at(key).pieces) {
            to.push_back({piece.mesh, {key.x * width, piece.y * width, key.z * width}, static_cast<float>(1 << key.level), skirts});
        }
    };
    for (const Key& key : drawn_) {
        const std::uint8_t skirts = skirts_of(key);
        put(key, skirts, items);
        if (key.level < kCasterLevel) {
            const int columns = 1 << (kCasterLevel - key.level);
            const Key coarse{kCasterLevel, floor_div(key.x, columns), floor_div(key.z, columns)};
            const double width = width_of(coarse.level), x = std::abs((coarse.x + 0.5) * width - drawn_from_.x), z = std::abs((coarse.z + 0.5) * width - drawn_from_.z);
            const auto found = columns_.find(coarse);
            if (found == columns_.end()) {  // still loading, or dropped when memory was scarce: then this one throws its own shadow
                put(key, skirts, coarser);
                continue;
            }
            double y = 0;
            for (const Piece& piece : found->second.pieces) {
                y = std::max({y, std::abs(piece.y * width - drawn_from_.y), std::abs((piece.y + 1) * width - drawn_from_.y)});
            }
            if (std::hypot(x + width / 2, y, z + width / 2) < coarse_within - kStep) {
                coarse_casters_.push_back(coarse);
                continue;
            }
        }
        put(key, skirts, coarser);
    }
    std::ranges::sort(coarse_casters_);
    const auto [from, to] = std::ranges::unique(coarse_casters_);
    coarse_casters_.erase(from, to);
    for (const Key& key : coarse_casters_) {
        put(key, 0, coarser);
    }
    return true;
}

}  // namespace engine
