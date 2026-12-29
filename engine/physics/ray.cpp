#include "engine/physics/ray.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace engine {

std::optional<Seen> look_along(Ground& ground, Place from, Vec3 direction, double reach, bool stops_at_liquids) {
    constexpr double kNever = std::numeric_limits<double>::infinity();
    const double length = std::hypot(double{direction.x}, double{direction.y}, double{direction.z});
    const std::array<double, 3> start{from.x, from.y, from.z}, along{direction.x / length, direction.y / length, direction.z / length};
    std::array<int, 3> cell{}, step{};
    std::array<double, 3> next{}, each{};  // the distance at which the line enters the next cell along an axis, and from one to the next
    for (std::size_t i = 0; i < 3; ++i) {
        const double corner = std::floor(start[i]);
        cell[i] = static_cast<int>(corner);
        step[i] = along[i] > 0 ? 1 : along[i] < 0 ? -1 : 0;
        each[i] = step[i] == 0 ? kNever : 1 / std::abs(along[i]);
        next[i] = step[i] == 0 ? kNever : (step[i] > 0 ? corner + 1 - start[i] : start[i] - corner) * each[i];
    }
    const auto against = [&](std::size_t axis) { return static_cast<Side>(2 * axis + (step[axis] > 0 ? 1 : 0)); };  // the side that faces the eye

    for (double entered = 0; entered <= reach;) {
        const Int3 place{cell[0], cell[1], cell[2]};
        const CellId id = ground.cells.at(place);
        if (ground.solids->feel(id) != Feel::liquid || stops_at_liquids) {
            double nearest = kNever;
            Side side = Side::up;
            for (const SolidBox& box : ground.solids->boxes(id)) {
                double in = -kNever, out = kNever;
                std::size_t in_axis = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    const double low = cell[i] + static_cast<double>(box.low[i]) / static_cast<double>(kGrains) - start[i];
                    const double high = cell[i] + static_cast<double>(box.high[i]) / static_cast<double>(kGrains) - start[i];
                    if (step[i] == 0) {
                        if (low > 0 || high <= 0) {
                            out = -kNever;
                        }
                        continue;
                    }
                    const double a = (step[i] > 0 ? low : high) / along[i], b = (step[i] > 0 ? high : low) / along[i];
                    if (a > in) {
                        in = a;
                        in_axis = i;
                    }
                    out = std::min(out, b);
                }
                // An eye inside a box sees that box at once.
                if (in < out && out > 0 && std::max(in, 0.0) < nearest) {
                    nearest = std::max(in, 0.0);
                    side = against(in_axis);
                }
            }
            if (nearest <= reach) {
                return Seen{place, id, side, nearest, {from.x + along[0] * nearest, from.y + along[1] * nearest, from.z + along[2] * nearest}};
            }
        }
        const std::size_t axis = next[0] <= next[1] ? (next[0] <= next[2] ? 0 : 2) : (next[1] <= next[2] ? 1 : 2);
        entered = next[axis];
        next[axis] += each[axis];
        cell[axis] += step[axis];
    }
    return std::nullopt;
}

}  // namespace engine
