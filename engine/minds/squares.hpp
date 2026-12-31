// Who is near whom, for one step: all of them in order of the square they stand in, so that a question reads only nine squares. Made anew in each step,
// because almost everybody moves.
#pragma once

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

class Squares {
public:
    // `at_of(i)` is the place of each i below `count`. `edge`: how far a question reaches, in metres.
    template <typename AtOf>
    void sort_in(std::size_t count, float edge, const AtOf& at_of) {
        edge_ = edge;
        in_order_.clear();
        in_order_.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const Place at = at_of(i);
            in_order_.push_back({square(at.x, 0), square(at.z, 0), i});
        }
        std::ranges::sort(in_order_);
    }
    // Calls use(i) for all that are nearer than the edge along x and along z, at any height, and for some that are farther away. Always in the same order.
    template <typename Use>
    void around(const Place& at, Use&& use) const {
        for (int x = -1; x <= 1; ++x) {
            const std::int64_t column = square(at.x, x);
            const auto first = std::ranges::lower_bound(in_order_, Entry{column, square(at.z, -1), 0});
            for (auto it = first; it != in_order_.end() && it->x == column && it->z <= square(at.z, 1); ++it) {
                use(it->who);
            }
        }
    }

private:
    struct Entry {
        std::int64_t x, z;
        std::uint32_t who;
        friend auto operator<=>(const Entry&, const Entry&) = default;
    };
    std::int64_t square(double at, int next) const { return static_cast<std::int64_t>(std::floor(at / static_cast<double>(edge_))) + next; }
    float edge_ = 1;
    std::vector<Entry> in_order_;
};

}  // namespace engine
