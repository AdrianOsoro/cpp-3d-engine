#include "play/terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace play {

namespace {

constexpr int kReach = 6;              // blocks up or down
constexpr double kFresh = 6;           // seconds
constexpr double kForget = 30;
constexpr double kOtherLevel = 2.6;    // further up or down than this, the answer may be about a bridge or a cellar

// They look low to one who asks for a place to stand, but stop every wheel.
bool is_barrier(std::string_view block) {
    static constexpr std::array<std::string_view, 9> kBarriers{"_fence", "_wall", "_pane", "iron_bars", "_leaves", "glass", "_door", "chain", "azalea"};
    return std::ranges::any_of(kBarriers, [&](std::string_view part) { return block.contains(part); });
}

bool is_smooth(std::string_view block) {
    static constexpr std::array<std::string_view, 8> kSmooth{"concrete", "terracotta", "stone", "andesite", "deepslate", "brick", "planks", "_path"};
    return std::ranges::any_of(kSmooth, [&](std::string_view part) { return block.contains(part); });
}

std::pair<int, int> cell_of(double x, double z) { return {static_cast<int>(std::floor(x)), static_cast<int>(std::floor(z))}; }

}  // namespace

Terrain::Cell Terrain::at(double x, double z, double y) const {
    const auto found = known_.find(cell_of(x, z));
    if (found == known_.end()) {
        return {};
    }
    // The answer is the nearest floor to the height asked about, so it holds for all heights between the two as well.
    const auto [low, high] = std::minmax(found->second.at_height, found->second.cell.height);
    if (y < low - kOtherLevel || y > high + kOtherLevel) {
        return {};
    }
    return found->second.cell;
}

void Terrain::look_round(double x, double z, double y, double reach, double now, int most) {
    const int r = static_cast<int>(std::ceil(reach));
    const auto [cx, cz] = cell_of(x, z);
    std::vector<std::pair<double, Key>> wanted;
    for (int i = -r; i <= r; ++i) {
        for (int k = -r; k <= r; ++k) {
            const double away = std::hypot(i, k);
            const Key key{cx + i, cz + k};
            if (away > reach || waiting_.contains(key)) {
                continue;
            }
            const auto found = known_.find(key);
            const bool known = found != known_.end() && at(cx + i + 0.5, cz + k + 0.5, y).kind != Kind::unknown;
            if (known && now - found->second.when < kFresh) {
                continue;
            }
            wanted.emplace_back(away + (known ? 1000 : 0), key);  // what is only old can wait
        }
    }
    const auto count = std::min(wanted.size(), static_cast<std::size_t>(most));
    std::ranges::partial_sort(wanted, wanted.begin() + static_cast<std::ptrdiff_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        const Key key = wanted[i].second;
        waiting_.insert(key);
        to_ask_.push_back({key.first, static_cast<int>(std::floor(y + 0.3)), key.second, kReach});
    }
}

std::vector<GroundQuestion> Terrain::take_questions() {
    asked_ = std::move(to_ask_);
    to_ask_.clear();
    return asked_;
}

void Terrain::hear(const std::vector<Ground>& answers, double now) {
    for (std::size_t i = 0; i < asked_.size(); ++i) {
        const GroundQuestion& q = asked_[i];
        const Key key{q.x, q.z};
        waiting_.erase(key);
        if (i >= answers.size() || answers[i].kind == GroundKind::not_loaded) {
            continue;
        }
        const Ground& g = answers[i];
        Cell cell;
        cell.height = g.height;
        cell.depth = g.depth;
        cell.asphalt = is_smooth(g.block);
        switch (g.kind) {
            case GroundKind::ground: cell.kind = is_barrier(g.block) ? Kind::blocked : Kind::ground; break;
            case GroundKind::water: cell.kind = Kind::water; break;
            default: cell.kind = Kind::blocked; break;  // a wall, or a chasm
        }
        if (cell.kind == Kind::blocked && g.kind != GroundKind::ground) {
            cell.height = q.y;
        }
        known_[key] = {cell, static_cast<double>(q.y), now};
    }
    asked_.clear();
}

void Terrain::forget_old(double now) {
    std::erase_if(known_, [&](const auto& entry) { return now - entry.second.when > kForget; });
}

}  // namespace play
