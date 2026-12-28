#include "life/commons.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

#include "life/cast.hpp"

namespace {

constexpr int kReach = 3;            // blocks up or down from the expected height
constexpr float kHighestStep = 0.6F;  // stairs and slabs, but not onto a stall
constexpr double kShoulder = 0.32;   // half of a person's width
constexpr std::array<std::pair<int, int>, 8> kAround{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

}  // namespace

Commons::Commons(int x0, int z0, int width, int depth, int y)
    : x0_(x0), z0_(z0), width_(width), depth_(depth), y_(y), cells_(static_cast<std::size_t>(width * depth)) {}

GroundQuestion Commons::question(int cell) const { return {x0_ + cell % width_, y_, z0_ + cell / width_, kReach}; }

void Commons::hear(int cell, const Ground& ground, bool road) {
    Cell& c = cells_[static_cast<std::size_t>(cell)];
    c.free = suits(Moves::walks, true, ground) && ground.block != "farmland";
    c.height = ground.height;
    c.sky = ground.open_sky;
    c.road = road;
}

int Commons::cell_at(const Spot& at) const {
    const int x = static_cast<int>(std::floor(at.x)) - x0_, z = static_cast<int>(std::floor(at.z)) - z0_;
    return x < 0 || z < 0 || x >= width_ || z >= depth_ ? -1 : z * width_ + x;
}

Spot Commons::place(int cell) const {
    return {x0_ + cell % width_ + 0.5, cells_[static_cast<std::size_t>(cell)].height, z0_ + cell / width_ + 0.5};
}

bool Commons::can_step(int from, int to) const {
    const Cell &a = cells_[static_cast<std::size_t>(from)], &b = cells_[static_cast<std::size_t>(to)];
    return a.free && b.free && std::abs(a.height - b.height) <= kHighestStep;
}

void Commons::finish() {
    std::vector<int> piece(cells_.size(), -1);
    std::vector<int> largest;
    for (int start = 0; start < size(); ++start) {
        const Cell& c = cells_[static_cast<std::size_t>(start)];
        if (!c.free || !c.sky || piece[static_cast<std::size_t>(start)] >= 0) {
            continue;
        }
        std::vector<int> found{start};
        piece[static_cast<std::size_t>(start)] = start;
        for (std::size_t i = 0; i < found.size(); ++i) {
            const int x = found[i] % width_, z = found[i] / width_;
            for (std::size_t n = 0; n < 4; ++n) {
                const int nx = x + kAround[n].first, nz = z + kAround[n].second, next = nz * width_ + nx;
                if (nx >= 0 && nz >= 0 && nx < width_ && nz < depth_ && piece[static_cast<std::size_t>(next)] < 0 && can_step(found[i], next)) {
                    piece[static_cast<std::size_t>(next)] = start;
                    found.push_back(next);
                }
            }
        }
        if (found.size() > largest.size()) {
            largest = std::move(found);
        }
    }
    std::ranges::sort(largest);
    open_.clear();
    for (const int cell : largest) {
        Cell& c = cells_[static_cast<std::size_t>(cell)];
        c.main = true;
        if (!c.road) {
            open_.push_back(cell);
        }
    }
}

// Can one walk straight from one place to the other, shoulders and all?
bool Commons::straight(const Spot& a, const Spot& b) const {
    const double length = std::hypot(b.x - a.x, b.z - a.z), dx = (b.x - a.x) / length, dz = (b.z - a.z) / length;
    int before = cell_at(a);
    for (double s = 0; s <= length; s += 0.25) {
        for (const double side : {-kShoulder, 0.0, kShoulder}) {
            const int cell = cell_at({a.x + dx * s - dz * side, 0, a.z + dz * s + dx * side});
            if (cell < 0 || !can_step(before, cell)) {
                return false;
            }
            if (side == 0) {
                before = cell;
            }
        }
    }
    return true;
}

std::optional<Path> Commons::way(int from, int to) const {
    if (from < 0 || to < 0 || from == to || !cells_[static_cast<std::size_t>(from)].main || !cells_[static_cast<std::size_t>(to)].main) {
        return std::nullopt;
    }
    // The shortest way from cell to cell (A*); cells as neighbours, corners only where both sides are free.
    std::vector<float> cost(cells_.size(), 1e9F);
    std::vector<int> came(cells_.size(), -1);
    const auto rest = [&](int cell) { return static_cast<float>(std::hypot(cell % width_ - to % width_, cell / width_ - to / width_)); };
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
    cost[static_cast<std::size_t>(from)] = 0;
    open.emplace(rest(from), from);
    while (!open.empty() && open.top().second != to) {
        const int cell = open.top().second;
        open.pop();
        const int x = cell % width_, z = cell / width_;
        for (const auto& [dx, dz] : kAround) {
            const int nx = x + dx, nz = z + dz, next = nz * width_ + nx;
            if (nx < 0 || nz < 0 || nx >= width_ || nz >= depth_ || !can_step(cell, next) || (dx != 0 && dz != 0 && (!can_step(cell, z * width_ + nx) || !can_step(cell, nz * width_ + x)))) {
                continue;
            }
            const float total = cost[static_cast<std::size_t>(cell)] + (dx != 0 && dz != 0 ? 1.414F : 1.0F);
            if (total < cost[static_cast<std::size_t>(next)] - 1e-4F) {
                cost[static_cast<std::size_t>(next)] = total;
                came[static_cast<std::size_t>(next)] = cell;
                open.emplace(total + rest(next), next);
            }
        }
    }
    if (open.empty()) {
        return std::nullopt;
    }
    std::vector<Spot> corners;
    for (int cell = to; cell >= 0; cell = came[static_cast<std::size_t>(cell)]) {
        corners.push_back(place(cell));
    }
    std::ranges::reverse(corners);
    // People do not walk from cell to cell but straight to the next corner.
    Path path;
    path.add(corners.front());
    for (std::size_t i = 0; i + 1 < corners.size();) {
        constexpr std::size_t kFarthest = 24;
        std::size_t next = std::min(corners.size() - 1, i + kFarthest);
        while (next > i + 1 && !straight(corners[i], corners[next])) {
            --next;
        }
        const double length = std::hypot(corners[next].x - corners[i].x, corners[next].z - corners[i].z);
        const int pieces = std::max(1, static_cast<int>(length * 2));
        for (int n = 1; n <= pieces; ++n) {
            Spot p{lerp(corners[i].x, corners[next].x, static_cast<double>(n) / pieces), 0, lerp(corners[i].z, corners[next].z, static_cast<double>(n) / pieces)};
            p.y = cells_[static_cast<std::size_t>(cell_at(p))].height;
            path.add(p);
        }
        i = next;
    }
    return path;
}
