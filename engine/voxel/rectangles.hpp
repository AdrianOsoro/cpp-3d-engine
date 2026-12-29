// Joins equal squares on a flat grid into as few rectangles as a simple, quick method finds: take the first square left,
// grow to the right as far as possible, then grow all of that downwards.
#pragma once

#include <bit>
#include <cstdint>
#include <span>

namespace engine {

// rows[v] has a bit for each u where there is a square; all are taken away. key(u, v) tells which squares are equal, and
// take(u0, v0, u1, v1) receives each rectangle, u1 and v1 not included. grows_u(key) and grows_v(key) say whether such a square
// may be joined with an equal one beside it, or below it.
template <typename Key, typename GrowsU, typename GrowsV, typename Take>
void join_squares(std::span<std::uint32_t> rows, Key key, GrowsU grows_u, GrowsV grows_v, Take take) {
    const int height = static_cast<int>(rows.size());
    for (int v = 0; v < height; ++v) {
        while (rows[static_cast<std::size_t>(v)] != 0) {
            std::uint32_t& row = rows[static_cast<std::size_t>(v)];
            const int u0 = std::countr_zero(row);
            const auto wanted = key(u0, v);
            const int longest = grows_u(wanted) ? std::countr_one(row >> u0) : 1;
            int u1 = u0 + 1;
            while (u1 < u0 + longest && key(u1, v) == wanted) {
                ++u1;
            }
            const std::uint32_t taken = (u1 - u0 == 32 ? ~0U : (1U << (u1 - u0)) - 1) << u0;
            row &= ~taken;
            int v1 = v + 1;
            for (; v1 < height && grows_v(wanted) && (rows[static_cast<std::size_t>(v1)] & taken) == taken; ++v1) {
                bool equal = true;
                for (int u = u0; u < u1 && equal; ++u) {
                    equal = key(u, v1) == wanted;
                }
                if (!equal) {
                    break;
                }
                rows[static_cast<std::size_t>(v1)] &= ~taken;
            }
            take(u0, v, u1, v1);
        }
    }
}

}  // namespace engine
