#include "engine/view/triangle_tree.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::size_t kBins = 16;
constexpr std::uint32_t kFew = 4;       // so many triangles in one box are quicker looked at than told apart
constexpr std::uint32_t kUneven = 30;   // so many times a box may be parted as is best; from then on into halves, or the tree could grow deeper than kDeepest
constexpr std::size_t kDeepest = 64;
constexpr float kRounds = 1.0000005F;   // more than rounding may have taken away
constexpr float kBeyond = std::numeric_limits<float>::infinity();

struct Bounds {
    std::array<float, 3> low{kBeyond, kBeyond, kBeyond}, high{-kBeyond, -kBeyond, -kBeyond};
    void take(const Bounds& other) {
        for (std::size_t i = 0; i < 3; ++i) {
            low[i] = std::min(low[i], other.low[i]), high[i] = std::max(high[i], other.high[i]);
        }
    }
    void take(Vec3 at) { take({{at.x, at.y, at.z}, {at.x, at.y, at.z}}); }
    float middle(std::size_t axis) const { return (low[axis] + high[axis]) * 0.5F; }
    float surface() const {  // half of it
        const float x = high[0] - low[0], y = high[1] - low[1], z = high[2] - low[2];
        return x < 0 ? 0 : x * y + y * z + z * x;
    }
};

}  // namespace

struct TriangleTree::Building {
    std::vector<Bounds> bounds;  // of each triangle, in the order given
    std::vector<std::uint32_t> order;
    std::vector<std::uint32_t> deep;  // of each node
};

TriangleTree::TriangleTree(std::span<const Vec3> corners) {
    if (corners.size() % 3 != 0 || corners.size() / 3 >= kNone) {
        throw std::invalid_argument("a triangle has three corners");
    }
    if (!std::ranges::all_of(corners, [](Vec3 at) { return std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z); })) {
        throw std::invalid_argument("a triangle has a corner that is nowhere");
    }
    const std::size_t count = corners.size() / 3;
    if (count == 0) {
        return;
    }
    Building all{.bounds = std::vector<Bounds>(count), .order = std::vector<std::uint32_t>(count), .deep = {0}};
    for (std::size_t i = 0; i < count; ++i) {
        all.order[i] = static_cast<std::uint32_t>(i);
        for (std::size_t corner = 0; corner < 3; ++corner) {
            all.bounds[i].take(corners[3 * i + corner]);
        }
    }
    nodes_.reserve(2 * count);
    nodes_.push_back({.low = {}, .first = 0, .high = {}, .count = static_cast<std::uint32_t>(count)});
    for (std::uint32_t node = 0; node < nodes_.size(); ++node) {  // those below are added at the end
        split(all, node);
    }
    triangles_.reserve(count);
    for (const std::uint32_t which : all.order) {
        const Vec3 corner = corners[3 * std::size_t{which}];
        triangles_.push_back({corner, corners[3 * std::size_t{which} + 1] - corner, corners[3 * std::size_t{which} + 2] - corner, which});
    }
}

// Where to part them so that a ray has the least to do: the chance to meet a box grows with its surface. Not every place is tried, only the edges between
// kBins equal parts: Wald, "On fast Construction of SAH-based Bounding Volume Hierarchies" (2007).
void TriangleTree::split(Building& all, std::uint32_t number) {
    const std::uint32_t begin = nodes_[number].first, count = nodes_[number].count;
    const auto own = std::span(all.order).subspan(begin, count);
    Bounds round, middles;
    for (const std::uint32_t which : own) {
        const Bounds& one = all.bounds[which];
        round.take(one);
        middles.take(Vec3{one.middle(0), one.middle(1), one.middle(2)});
    }
    nodes_[number].low = round.low, nodes_[number].high = round.high;
    if (count <= kFew) {
        return;
    }
    float best = kBeyond;
    std::size_t best_axis = 3, best_edge = 0;
    const auto bin_of = [&](const Bounds& one, std::size_t axis) {
        return std::min(static_cast<std::size_t>((one.middle(axis) - middles.low[axis]) / (middles.high[axis] - middles.low[axis]) * kBins), kBins - 1);
    };
    for (std::size_t axis = 0; axis < 3 && all.deep[number] < kUneven; ++axis) {
        if (!(middles.high[axis] > middles.low[axis])) {
            continue;
        }
        std::array<Bounds, kBins> bins;
        std::array<std::uint32_t, kBins> counts{};
        for (const std::uint32_t which : own) {
            const std::size_t bin = bin_of(all.bounds[which], axis);
            bins[bin].take(all.bounds[which]), ++counts[bin];
        }
        std::array<float, kBins> above{};  // the work with all from that bin on
        Bounds sum;
        std::uint32_t so_many = 0;
        for (std::size_t i = kBins - 1; i > 0; --i) {
            sum.take(bins[i]), so_many += counts[i];
            above[i] = sum.surface() * static_cast<float>(so_many);
        }
        sum = {}, so_many = 0;
        for (std::size_t i = 1; i < kBins; ++i) {
            sum.take(bins[i - 1]), so_many += counts[i - 1];
            if (const float work = sum.surface() * static_cast<float>(so_many) + above[i]; so_many != 0 && so_many != count && work < best) {
                best = work, best_axis = axis, best_edge = i;
            }
        }
    }
    std::uint32_t left = count / 2;  // all in one place: any halves will do
    if (best_axis < 3) {
        left = static_cast<std::uint32_t>(std::ranges::partition(own, [&](std::uint32_t which) { return bin_of(all.bounds[which], best_axis) < best_edge; }).begin() - own.begin());
    }
    const auto below = static_cast<std::uint32_t>(nodes_.size());
    nodes_.push_back({.low = {}, .first = begin, .high = {}, .count = left});
    nodes_.push_back({.low = {}, .first = begin + left, .high = {}, .count = count - left});
    nodes_[number].first = below, nodes_[number].count = 0;
    all.deep.insert(all.deep.end(), 2, all.deep[number] + 1);
}

template <bool kAny>
TriangleTree::Hit TriangleTree::look(Vec3 from, Vec3 way, float most) const {
    Hit hit{.far = most};
    if (nodes_.empty()) {
        return hit;
    }
    const Vec3 by{1 / way.x, 1 / way.y, 1 / way.z};  // infinite where it does not go that way, and the comparisons below still come out right
    const auto enters = [&](const Node& node) {      // how far it is to the box, or kBeyond
        const float x0 = (node.low[0] - from.x) * by.x, x1 = (node.high[0] - from.x) * by.x;
        const float y0 = (node.low[1] - from.y) * by.y, y1 = (node.high[1] - from.y) * by.y;
        const float z0 = (node.low[2] - from.z) * by.z, z1 = (node.high[2] - from.z) * by.z;
        const float in = std::max(std::max(std::min(x0, x1), std::min(y0, y1)), std::max(std::min(z0, z1), 0.0F));
        const float out = std::min(std::min(std::max(x0, x1), std::max(y0, y1)), std::min(std::max(z0, z1), hit.far));
        return in <= out * kRounds ? in : kBeyond;
    };
    struct Waits {
        std::uint32_t node;
        float far;
    };
    std::array<Waits, kDeepest> waiting;
    std::size_t waits = 0;
    std::uint32_t at = 0;
    while (true) {
        const Node& node = nodes_[at];
        if (node.count == 0) {
            Waits near{node.first, enters(nodes_[node.first])}, other{node.first + 1, enters(nodes_[node.first + 1])};
            if (other.far < near.far) {
                std::swap(near, other);
            }
            if (near.far != kBeyond) {
                if (other.far != kBeyond) {
                    waiting[waits++] = other;
                }
                at = near.node;
                continue;
            }
        } else {
            // Möller and Trumbore, "Fast, Minimum Storage Ray/Triangle Intersection" (1997).
            for (std::uint32_t i = node.first; i < node.first + node.count; ++i) {
                const Triangle& one = triangles_[i];
                const Vec3 p = cross(way, one.to_third), s = from - one.corner, q = cross(s, one.to_second);
                const float scale = 1 / dot(one.to_second, p), u = dot(s, p) * scale, v = dot(way, q) * scale, far = dot(one.to_third, q) * scale;
                if (u >= 0 && v >= 0 && u + v <= 1 && far > 0 && far < hit.far) {  // false if the triangle is seen from its edge, for then they are not numbers
                    hit = {far, one.which};
                    if (kAny) {
                        return hit;
                    }
                }
            }
        }
        do {
            if (waits == 0) {
                return hit;
            }
            --waits;
        } while (waiting[waits].far >= hit.far);
        at = waiting[waits].node;
    }
}

TriangleTree::Hit TriangleTree::first(Vec3 from, Vec3 way, float most) const { return look<false>(from, way, most); }
bool TriangleTree::any(Vec3 from, Vec3 way, float most) const { return look<true>(from, way, most).which != kNone; }

}  // namespace engine
