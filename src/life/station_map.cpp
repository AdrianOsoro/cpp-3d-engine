#include "life/station_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

StationMap::StationMap(const std::vector<StationPlan::Floors>& parts) {
    if (parts.empty()) {
        return;
    }
    int x1 = parts.front().x0, z1 = parts.front().z0;
    x0_ = x1;
    z0_ = z1;
    for (const StationPlan::Floors& f : parts) {
        x0_ = std::min(x0_, f.x0);
        z0_ = std::min(z0_, f.z0);
        x1 = std::max(x1, f.x0 + f.width);
        z1 = std::max(z1, f.z0 + f.depth);
    }
    width_ = x1 - x0_;
    depth_ = z1 - z0_;
    feet_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(depth_) * StationPlan::kLevels, StationPlan::kNone);
    for (const StationPlan::Floors& f : parts) {
        for (int z = 0; z < f.depth; ++z) {
            const auto from = f.feet.begin() + static_cast<std::ptrdiff_t>(z) * f.width * StationPlan::kLevels;
            std::copy_n(from, f.width * StationPlan::kLevels, feet_.begin() + (static_cast<std::ptrdiff_t>(z + f.z0 - z0_) * width_ + f.x0 - x0_) * StationPlan::kLevels);
        }
    }
}

Spot StationMap::place(int cell) const {
    const Column c = column(cell);
    return {c.x + 0.5, StationPlan::height(feet_[static_cast<std::size_t>(cell)]) / 2.0, c.z + 0.5};
}

int StationMap::cell_at(const Spot& at, double reach) const {
    int best = -1;
    double nearest = reach;
    const int r = static_cast<int>(std::ceil(reach)), mx = static_cast<int>(std::floor(at.x)), mz = static_cast<int>(std::floor(at.z));
    for (int z = std::max(mz - r, z0_); z <= std::min(mz + r, z0_ + depth_ - 1); ++z) {
        for (int x = std::max(mx - r, x0_); x <= std::min(mx + r, x0_ + width_ - 1); ++x) {
            const int first = ((z - z0_) * width_ + x - x0_) * StationPlan::kLevels;
            for (int cell = first; cell < first + StationPlan::kLevels && feet_[static_cast<std::size_t>(cell)] != StationPlan::kNone; ++cell) {
                const Spot p = place(cell);
                // A stair climbs a whole block from one edge to the other, and place() gives its middle.
                const double climbs = StationPlan::is_stair(feet_[static_cast<std::size_t>(cell)]) ? 0.5 : 0;
                const double away = std::hypot(p.x - at.x, p.z - at.z) + 2 * std::max(0.0, std::abs(p.y - at.y) - climbs);
                if (away < nearest) {
                    nearest = away;
                    best = cell;
                }
            }
        }
    }
    return best;
}

int StationMap::step(int cell, int dx, int dz) const {
    const Column c = column(cell);
    const int x = c.x + dx - x0_, z = c.z + dz - z0_;
    if (x < 0 || z < 0 || x >= width_ || z >= depth_) {
        return -1;
    }
    const std::int16_t here = feet_[static_cast<std::size_t>(cell)];
    const int first = (z * width_ + x) * StationPlan::kLevels;
    for (int other = first; other < first + StationPlan::kLevels; ++other) {
        const std::int16_t there = feet_[static_cast<std::size_t>(other)];
        if (there == StationPlan::kNone) {
            break;
        }
        // Half a block is a step; from stair to stair it is a whole one.
        const int most = StationPlan::is_stair(here) && StationPlan::is_stair(there) ? 2 : 1;
        if (std::abs(StationPlan::height(there) - StationPlan::height(here)) <= most) {
            return other;
        }
    }
    return -1;
}

std::vector<int> StationMap::ways_to(int goal) const {
    // Costs are small whole numbers, so a ring of lists takes the place of a heap, and the order is always the same.
    constexpr int kStraight = 5, kAslant = 7, kBesideWall = 4, kRing = 16;
    std::vector<int> next(feet_.size(), -1), cost(feet_.size(), 1 << 30);
    std::array<std::vector<int>, kRing> open;
    next[static_cast<std::size_t>(goal)] = goal;
    cost[static_cast<std::size_t>(goal)] = 0;
    open[0].push_back(goal);
    constexpr std::array<std::pair<int, int>, 8> kAround{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}}};
    for (int now = 0, empty = 0; empty < kRing; ++now) {
        std::vector<int>& here = open[static_cast<std::size_t>(now % kRing)];
        empty = here.empty() ? empty + 1 : 0;
        for (std::size_t i = 0; i < here.size(); ++i) {
            const int cell = here[i];
            if (cost[static_cast<std::size_t>(cell)] != now) {
                continue;
            }
            std::array<int, 4> beside{};
            for (std::size_t d = 0; d < 4; ++d) {
                beside[d] = step(cell, kAround[d].first, kAround[d].second);
            }
            for (std::size_t d = 0; d < 8; ++d) {
                int to = d < 4 ? beside[d] : -1;
                if (d >= 4 && beside[d - 4] >= 0 && beside[(d - 3) % 4] >= 0) {
                    to = step(cell, kAround[d].first, kAround[d].second);  // not round a corner that is built
                }
                if (to < 0) {
                    continue;
                }
                bool wall = false;
                for (std::size_t k = 0; k < 4 && !wall; ++k) {
                    wall = step(to, kAround[k].first, kAround[k].second) < 0;
                }
                const int its = now + (d < 4 ? kStraight : kAslant) + (wall ? kBesideWall : 0);
                if (its < cost[static_cast<std::size_t>(to)]) {
                    cost[static_cast<std::size_t>(to)] = its;
                    next[static_cast<std::size_t>(to)] = cell;
                    open[static_cast<std::size_t>(its % kRing)].push_back(to);
                }
            }
        }
        here.clear();
    }
    return next;
}

// On one level floor, with nothing beside the line.
bool StationMap::straight(int from, int to) const {
    const Spot a = place(from), b = place(to);
    if (a.y != b.y) {
        return false;
    }
    const double length = std::hypot(b.x - a.x, b.z - a.z);
    for (double s = 0; s <= length; s += 0.25) {
        const double t = length > 0 ? s / length : 0, x = a.x + (b.x - a.x) * t, z = a.z + (b.z - a.z) * t;
        for (const double ox : {-0.3, 0.3}) {
            for (const double oz : {-0.3, 0.3}) {
                const int cx = static_cast<int>(std::floor(x + ox)) - x0_, cz = static_cast<int>(std::floor(z + oz)) - z0_;
                const int first = (cz * width_ + cx) * StationPlan::kLevels;
                const auto level = feet_.begin() + first;
                if (cx < 0 || cz < 0 || cx >= width_ || cz >= depth_ || std::none_of(level, level + StationPlan::kLevels, [&](std::int16_t f) { return f != StationPlan::kNone && StationPlan::height(f) / 2.0 == a.y; })) {
                    return false;
                }
            }
        }
    }
    return true;
}

std::optional<Path> StationMap::path(const std::vector<int>& ways, int from) const {
    if (from < 0 || ways[static_cast<std::size_t>(from)] < 0) {
        return std::nullopt;
    }
    std::vector<int> cells{from};
    while (ways[static_cast<std::size_t>(cells.back())] != cells.back()) {
        cells.push_back(ways[static_cast<std::size_t>(cells.back())]);
    }
    Path out;
    out.add(place(from));
    constexpr std::size_t kFarthest = 40;
    for (std::size_t i = 0; i + 1 < cells.size();) {
        std::size_t k = i + 1;
        for (std::size_t far = std::min(i + kFarthest, cells.size() - 1); far > k; far = i + (far - i) * 2 / 3) {
            if (straight(cells[i], cells[far])) {
                k = far;
                break;
            }
        }
        out.add(place(cells[k]));
        i = k;
    }
    return out;
}
