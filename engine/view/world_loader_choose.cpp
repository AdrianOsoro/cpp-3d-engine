// What to draw: the columns in view, each as fine as its distance asks for. And what throws shadows.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <vector>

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
    const float level = std::hypot(camera.forward.x, camera.forward.z);
    looks_ = level > 0.01F ? Vec3{camera.forward.x / level, 0, camera.forward.z / level} : Vec3{};
    items.clear();
    if (!has_patterns_) {
        state_.gaps = 1;
        return;
    }
    const Sight sight(camera);
    const auto region = [](double v) { return static_cast<int>(std::floor(v / kRegionEdge)); };
    const RegionsRound round{region(camera.eye.x - rules_.view), region(camera.eye.z - rules_.view), region(camera.eye.x + rules_.view), region(camera.eye.z + rules_.view)};
    const bool grown = tree_is_old_ || round != round_;
    if (grown) {
        round_ = round;
        grow_tree();
    }
    walked_.clear();
    for (std::size_t i = 0; i < roots_; ++i) {
        const Node& root = tree_[i];
        if (distance(root.key, camera.eye) >= rules_.view) {
            continue;
        }
        if (root.column != nullptr) {
            walk(root, sight);
        } else {
            state_.gaps += in_view(root.key, sight) ? 1 : 0;  // only a whole region: finer ones are looked at when all are ready
        }
    }
    if (grown || walked_ != walked_before_) {
        list_drawn();
    }
    found_.clear();
    for (const Standing& column : standing_) {
        if (!in_view(column.key, sight)) {
            continue;
        }
        const double width = width_of(column.key.level);
        for (std::size_t i = column.first; i < column.first + column.count; ++i) {
            const Place& corner = pieces_[i].corner;
            const Vec3 low = corner - camera.eye, high = Place{corner.x + width, corner.y + width, corner.z + width} - camera.eye;
            if (sight.sees(low, high)) {
                const auto gap = [](float a, float b) { return std::max({a, -b, 0.0F}); };
                const float away = std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z));
                found_.push_back(std::uint64_t{std::bit_cast<std::uint32_t>(away)} << 32 | i);  // the bits of floats from 0 up are in the order of the floats
            }
        }
    }
    std::ranges::sort(found_);
    for (const std::uint64_t found : found_) {
        items.push_back(pieces_[static_cast<std::uint32_t>(found)]);
    }
}

// All columns that are ready, from the regions down. A region beyond the edge of the world is left out: nothing of it is drawn or waited for.
void WorldLoader::grow_tree() {
    const auto look = [this](const Key& key) -> const Column* {
        const auto found = columns_.find(key);
        return found != columns_.end() && found->second.ready ? &found->second : nullptr;
    };
    tree_is_old_ = false;
    tree_.clear();
    for (int z = round_.north; z <= round_.south; ++z) {
        for (int x = round_.west; x <= round_.east; ++x) {
            const Key key{kCoarsest, x, z};
            if (const auto region = regions_.find(key); region == regions_.end() || !region->second.missing) {
                tree_.push_back({key, look(key)});
            }
        }
    }
    roots_ = tree_.size();
    for (std::size_t i = 0; i < tree_.size(); ++i) {
        const Key key = tree_[i].key;
        if (tree_[i].column == nullptr || key.level == 0) {
            continue;
        }
        const auto parts = children(key);
        std::array<const Column*, 4> columns{};
        std::ranges::transform(parts, columns.begin(), look);
        if (std::ranges::contains(columns, nullptr)) {
            continue;
        }
        tree_[i].parts = static_cast<std::uint32_t>(tree_.size());
        for (std::size_t k = 0; k < parts.size(); ++k) {
            tree_.push_back({parts[k], columns[k]});
        }
    }
}

// Finds the columns to draw: the coarsest one that is fine enough for its distance, or the finest that is there.
void WorldLoader::walk(const Node& node, const Sight& sight) {
    if (splits(node.key, distance(node.key, drawn_from_), 0)) {
        if (node.parts != 0) {
            for (std::uint32_t i = 0; i < 4; ++i) {
                walk(tree_[node.parts + i], sight);
            }
            return;
        }
        state_.late += in_view(node.key, sight) ? 1 : 0;
    }
    walked_.push_back(static_cast<std::uint32_t>(&node - tree_.data()));
}

bool WorldLoader::in_view(const Key& key, const Sight& sight) const {
    constexpr double kLowest = -512, kHighest = 4096;
    const double width = width_of(key.level), x = key.x * width, z = key.z * width;
    return sight.sees(Place{x, kLowest, z} - drawn_from_, Place{x + width, kHighest, z + width} - drawn_from_);
}

// The columns that walk() has found, in order, with all their pieces. That stays the same from picture to picture while one only looks round,
// and mostly while one walks.
void WorldLoader::list_drawn() {
    walked_before_ = walked_;
    std::ranges::sort(walked_, {}, [this](std::uint32_t i) { return tree_[i].key; });
    drawn_before_.swap(drawn_);
    drawn_.clear();
    for (const std::uint32_t i : walked_) {
        drawn_.push_back(tree_[i].key);
    }
    if (drawn_ != drawn_before_) {
        ++drawn_changes_;
        find_skirts();
    }
    standing_.clear();
    pieces_.clear();
    for (std::size_t i = 0; i < drawn_.size(); ++i) {
        const std::vector<Piece>& pieces = tree_[walked_[i]].column->pieces;
        standing_.push_back({drawn_[i], pieces_.size(), pieces.size()});
        put(drawn_[i], pieces, skirts_[i], pieces_);
    }
}

void WorldLoader::put(const Key& key, std::span<const Piece> pieces, std::uint8_t skirts, std::vector<DrawItem>& to) {
    const double width = width_of(key.level);
    for (const Piece& piece : pieces) {
        to.push_back({piece.mesh, {key.x * width, piece.y * width, key.z * width}, static_cast<float>(1 << key.level), skirts});
    }
}

// The keys are in order, and so are their neighbours on any one side: so four places that only move on find them all, and nothing is searched for.
void WorldLoader::find_skirts() {
    skirts_.assign(drawn_.size(), 0);
    const auto look = [&](std::size_t& at, const Key& wanted) {
        while (at < drawn_.size() && drawn_[at] < wanted) {
            ++at;
        }
        return at < drawn_.size() && drawn_[at] == wanted;
    };
    std::array<std::size_t, kSideSteps.size()> at{};
    for (std::size_t i = 0; i < drawn_.size(); ++i) {
        const Key& key = drawn_[i];
        for (const Side side : {Side::east, Side::west, Side::south, Side::north}) {
            const Int3 step = kSideSteps[index_of(side)];
            const bool same = look(at[index_of(side)], {key.level, key.x + step.x, key.z + step.z});
            skirts_[i] |= static_cast<std::uint8_t>(same ? 0U : 1U << index_of(side));
        }
    }
}

bool WorldLoader::casters(double coarse_within, std::vector<DrawItem>& items, std::vector<DrawItem>& coarser) {
    constexpr double kStep = 8;  // metres. So far the eye may move before the coarser ones are chosen anew
    if (casters_for_ && casters_for_->mesh_changes == mesh_changes_ && casters_for_->coarse_within == coarse_within && casters_for_->drawn_changes == drawn_changes_ &&
        std::hypot(casters_for_->eye.x - drawn_from_.x, casters_for_->eye.y - drawn_from_.y, casters_for_->eye.z - drawn_from_.z) < kStep) {
        return false;
    }
    casters_for_ = {drawn_changes_, mesh_changes_, coarse_within, drawn_from_};
    items.clear();
    coarser.clear();
    coarse_casters_.clear();
    const auto put_column = [this](const Key& key, std::uint8_t skirts, std::vector<DrawItem>& to) { put(key, columns_.at(key).pieces, skirts, to); };
    for (std::size_t i = 0; i < drawn_.size(); ++i) {
        const Key& key = drawn_[i];
        const std::uint8_t skirts = skirts_[i];
        put_column(key, skirts, items);
        if (key.level < kCasterLevel) {
            const int columns = 1 << (kCasterLevel - key.level);
            const Key coarse{kCasterLevel, floor_div(key.x, columns), floor_div(key.z, columns)};
            const double width = width_of(coarse.level), x = std::abs((coarse.x + 0.5) * width - drawn_from_.x), z = std::abs((coarse.z + 0.5) * width - drawn_from_.z);
            const auto found = columns_.find(coarse);
            if (found == columns_.end()) {  // still loading, or dropped when memory was scarce: then this one throws its own shadow
                put_column(key, skirts, coarser);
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
        put_column(key, skirts, coarser);
    }
    std::ranges::sort(coarse_casters_);
    const auto [from, to] = std::ranges::unique(coarse_casters_);
    coarse_casters_.erase(from, to);
    for (const Key& key : coarse_casters_) {
        put_column(key, 0, coarser);
    }
    return true;
}

}  // namespace engine
