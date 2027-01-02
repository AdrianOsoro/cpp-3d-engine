#include "engine/render/nearest.hpp"

#include <algorithm>
#include <bit>
#include <functional>
#include <limits>
#include <tuple>
#include <utility>

#include "engine/render/curve.hpp"

namespace engine {

namespace {

constexpr std::size_t kFew = 4;
constexpr double kBeyond = std::numeric_limits<double>::infinity();
constexpr double kLess = 1 - 1e-12;  // a box is never taken to be farther than it is

constexpr double kAlike = 4;             // so many times as large as another one a triangle gets a tree of its own ...
constexpr std::uint32_t kSmallest = 12;  // ... but there are not more trees than these, and one

constexpr Exact3 lower(Exact3 a, Exact3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
constexpr Exact3 upper(Exact3 a, Exact3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
constexpr double largest_edge(Exact3 box) { return std::max({box.x, box.y, box.z}); }

NearOnTriangle on_line(Exact3 point, Exact3 a, Exact3 b) {
    const Exact3 way = b - a;
    const double along = dot(point - a, way), all = dot(way, way), share = all > 0 ? std::clamp(along / all, 0.0, 1.0) : 0;
    const Exact3 away = point - (a + way * share);
    return {dot(away, away), {1 - share, share, 0}};
}

}  // namespace

NearOnTriangle near_on(Exact3 point, Exact3 a, Exact3 b, Exact3 c) {
    const Exact3 ab = b - a, ac = c - a, out = cross(ab, ac), from = point - a;
    const double area = dot(out, out);
    if (area > 0) {
        const double to_b = dot(cross(from, ac), out) / area, to_c = dot(cross(ab, from), out) / area;
        if (to_b >= 0 && to_c >= 0 && to_b + to_c <= 1) {
            const double high = dot(from, out);
            return {high * high / area, {1 - to_b - to_c, to_b, to_c}};
        }
    }
    NearOnTriangle best = on_line(point, a, b);
    if (const NearOnTriangle other = on_line(point, b, c); other.squared < best.squared) {
        best = {other.squared, {0, other.shares[0], other.shares[1]}};
    }
    if (const NearOnTriangle other = on_line(point, c, a); other.squared < best.squared) {
        best = {other.squared, {other.shares[1], 0, other.shares[0]}};
    }
    return best;
}

NearestTriangle::NearestTriangle(std::span<const Exact3> corners) {
    const std::size_t count = corners.size() / 3;
    Exact3 low{kBeyond, kBeyond, kBeyond}, high = low * -1;
    for (const Exact3 at : corners) {
        low = lower(low, at), high = upper(high, at);
    }
    const double size = count > 0 ? largest_edge(high - low) : 0, by = size > 0 ? 1 / (3 * size) : 0;
    struct Key {
        std::uint32_t smaller;  // than all together: so many times by kAlike
        std::uint32_t which;
        std::uint64_t curve;
        bool operator<(const Key& o) const { return std::tie(smaller, curve, which) < std::tie(o.smaller, o.curve, o.which); }
    };
    std::vector<Key> order(count);
    for (std::size_t i = 0; i < count; ++i) {
        const Exact3 a = corners[3 * i], b = corners[3 * i + 1], c = corners[3 * i + 2], sum = (a - low) + (b - low) + (c - low);
        std::uint32_t smaller = 0;
        for (double own = largest_edge(upper(upper(a, b), c) - lower(lower(a, b), c)) * kAlike; own < size && smaller < kSmallest; own *= kAlike) {
            ++smaller;
        }
        order[i] = {smaller, static_cast<std::uint32_t>(i), place_on_curve(sum * by)};
    }
    std::ranges::sort(order, std::less<>{});
    corners_.reserve(3 * count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t from = 3 * std::size_t{order[i].which};
        corners_.insert(corners_.end(), {corners[from], corners[from + 1], corners[from + 2]});
        if (i + 1 == count || order[i + 1].smaller != order[i].smaller) {
            plant({.first = trees_.empty() ? 0 : trees_.back().end, .end = corners_.size()});
        }
    }
}

void NearestTriangle::plant(Tree tree) {
    tree.boxes = boxes_.size();
    tree.leaves = std::bit_ceil((tree.end - tree.first + 3 * kFew - 1) / (3 * kFew));
    boxes_.resize(tree.boxes + 2 * tree.leaves, {{kBeyond, kBeyond, kBeyond}, {-kBeyond, -kBeyond, -kBeyond}});
    const std::span<Box> own = std::span(boxes_).subspan(tree.boxes);
    for (std::size_t i = tree.first; i < tree.end; ++i) {
        Box& box = own[tree.leaves + (i - tree.first) / (3 * kFew)];
        box.low = lower(box.low, corners_[i]), box.high = upper(box.high, corners_[i]);
    }
    for (std::size_t i = tree.leaves - 1; i > 0; --i) {
        own[i] = {lower(own[2 * i].low, own[2 * i + 1].low), upper(own[2 * i].high, own[2 * i + 1].high)};
    }
    trees_.push_back(tree);
}

double NearestTriangle::squared(Exact3 from, double most, double enough) const {
    for (const Tree& tree : trees_) {
        most = most > enough ? squared(tree, from, most, enough) : most;
    }
    return most;
}

double NearestTriangle::squared(const Tree& tree, Exact3 from, double most, double enough) const {
    const Box* const own = boxes_.data() + tree.boxes;
    const auto away = [&](const Box& box) {
        const double x = std::max(std::max(box.low.x - from.x, from.x - box.high.x), 0.0), y = std::max(std::max(box.low.y - from.y, from.y - box.high.y), 0.0);
        const double z = std::max(std::max(box.low.z - from.z, from.z - box.high.z), 0.0);
        return (x * x + y * y + z * z) * kLess;
    };
    struct Waits {
        std::size_t box;
        double away;
    };
    std::array<Waits, 64> waiting;  // one for each storey of the tree, of which there are fewer than bits in a count
    std::size_t waits = 0;
    Waits at{1, away(own[1])};
    while (true) {
        if (at.away < most) {
            if (at.box < tree.leaves) {
                Waits near{2 * at.box, away(own[2 * at.box])}, other{2 * at.box + 1, away(own[2 * at.box + 1])};
                if (other.away < near.away) {
                    std::swap(near, other);
                }
                waiting[waits++] = other;
                at = near;
                continue;
            }
            const std::size_t first = tree.first + (at.box - tree.leaves) * 3 * kFew, end = std::min(first + 3 * kFew, tree.end);
            for (std::size_t i = first; i < end; i += 3) {
                most = std::min(most, near_on(from, corners_[i], corners_[i + 1], corners_[i + 2]).squared);
            }
            if (most <= enough) {
                return most;
            }
        }
        if (waits == 0) {
            return most;
        }
        at = waiting[--waits];
    }
}

}  // namespace engine
