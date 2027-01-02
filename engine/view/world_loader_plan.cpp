// Which regions and columns are wanted, how urgently, and what is let go.
#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr double kBehind = 2;  // see WorldLoader::turned_away

}  // namespace

double WorldLoader::distance_soon(const Key& key) const {
    return std::min({distance(key, eyes_[0]), distance(key, eyes_[1]), distance(key, eyes_[2])});
}

// 1 for what lies straight ahead, kBehind for what lies behind: so many times farther away it counts when it is chosen what to load first.
// Never infinite, for one turns round quicker than land loads.
double WorldLoader::turned_away(const Key& key) const {
    const double half = width_of(key.level) / 2.0, x = key.x * 2 * half + half - eyes_[0].x, z = key.z * 2 * half + half - eyes_[0].z, far = std::hypot(x, z);
    if (far <= 2 * half) {
        return 1;  // one stands in it, or right beside it
    }
    const double ahead = looks_.x == 0 && looks_.z == 0 ? 1 : (x * static_cast<double>(looks_.x) + z * static_cast<double>(looks_.z)) / far;
    return 1 + (kBehind - 1) * (1 - ahead) / 2;
}

// Marks all that is wanted from here, and lets go of the rest.
void WorldLoader::plan_all(Place eye, Vec3 velocity) {
    changed_ = false;
    planned_at_ = eye;
    planned_in_ = frame_;
    for (auto& [key, slot] : regions_) {
        slot.needed = kLevels;
    }
    wishes_.clear();
    const double speed = std::hypot(static_cast<double>(velocity.x), static_cast<double>(velocity.z));
    const double reach = rules_.view + rules_.spare + speed * rules_.ahead + kRegionEdge / 2.0;
    // As in plan(): what is there stays a little longer than it is asked for, or walking to and fro would load the edge again and again.
    each_root(eye, reach + rules_.spare, [&](const Key& key) {
        if (distance(key, eye) < reach || columns_.contains(key)) {
            plan(key);
        }
    });
    let_go();
}

// Marks what is wanted, from the coarsest column down, and notes what is missing.
void WorldLoader::plan(const Key& key) {
    if (const auto own = regions_.find(region_of(key)); own != regions_.end() && own->second.missing) {
        own->second.needed = std::min(own->second.needed, key.level);
        if (own->second.try_again != 0 && frame_ >= own->second.try_again && !own->second.under_way && !busy()) {
            ask_region(own->first, own->second);
        }
        return;
    }
    each_region_of(key, [&](const Key& region) {
        RegionSlot& slot = regions_[region];
        slot.needed = std::min(slot.needed, key.level);
    });
    Column& column = columns_[key];
    column.wanted_in = planned_in_;
    const double distance = distance_soon(key);
    if (!column.ready) {
        if (!column.under_way && frame_ >= column.try_again && may_fit(column.refused)) {
            // Finer columns by how far within their range they are: 1 is where one begins to be drawn. A whole region that is
            // missing would be a hole, so those go before all others.
            const double begins = rules_.full_detail * state_.detail * (1 << key.level);
            const double away = turned_away(key), urgency = key.level == kCoarsest ? distance * away / rules_.view - 1000 : distance * away / begins;
            wishes_.push_back({urgency, key});
        }
        return;
    }
    if (column.outdated && !column.under_way && frame_ >= column.try_again && may_fit(column.refused)) {
        wishes_.push_back({0, key});
    }
    if (key.level == 0) {
        return;
    }
    // Once there, finer columns stay a little longer, so that walking to and fro does not load the same again and again.
    const bool there = columns_.contains(children(key)[0]);
    if (splits(key, distance, rules_.spare * (there ? 2 : 1))) {
        for (const Key& child : children(key)) {
            plan(child);
        }
    }
}

void WorldLoader::let_go() {
    for (auto& [key, column] : columns_) {
        if (column.under_way) {
            column.given_up = column.wanted_in != planned_in_;
        }
    }
    for (auto& [key, slot] : regions_) {
        if (slot.under_way) {
            slot.given_up = slot.needed == kLevels;
        }
    }
    std::erase_if(columns_, [&](auto& entry) {
        Column& column = entry.second;
        if (column.wanted_in == planned_in_) {
            return false;
        }
        drop(column);
        return !column.under_way;
    });
    const std::size_t gone = std::erase_if(regions_, [&](auto& entry) {
        RegionSlot& slot = entry.second;
        if (slot.settling || !slot.stale.empty()) {
            return false;
        }
        for (int level = 0; level < kept_from(slot.needed); ++level) {
            SharedCells& cells = slot.levels[static_cast<std::size_t>(level)];
            state_.memory -= cells.bytes;
            if (cells.cells) {
                rubbish_.push_back(std::move(cells.cells));
            }
            cells = {};
        }
        return slot.needed == kLevels && !slot.busy();
    });
    tree_is_old_ = tree_is_old_ || gone > 0;
}

}  // namespace engine
