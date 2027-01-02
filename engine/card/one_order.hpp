// Lamps, puffs and waters in an order that is the same whoever was added first.
#pragma once

#include <algorithm>
#include <span>
#include <tuple>
#include <vector>

#include "engine/view/lamps.hpp"
#include "engine/view/puff.hpp"
#include "engine/view/water.hpp"

namespace engine {

// Light is added up, and smoke lies over smoke, in the order in which they come. So they get one that does not depend on who was added first.
inline auto numbers_of(Place at) { return std::tuple(at.x, at.y, at.z); }
inline auto numbers_of(Vec3 v) { return std::tuple(v.x, v.y, v.z); }
inline auto numbers_of(const Lamp& one) { return std::tuple(numbers_of(one.at), numbers_of(one.light), one.reach, one.shadows, one.body); }
inline auto numbers_of(const Puff& one) { return std::tuple(numbers_of(one.at), one.size, numbers_of(one.along), numbers_of(one.colour), one.thick, one.kelvin, one.ragged, one.seed, one.changed); }
inline auto numbers_of(const WaterSurface& one) { return std::tuple(numbers_of(one.corner), numbers_of(one.along), numbers_of(one.across), one.water); }
template <typename Thing>
void take_in_order(std::vector<Thing>& to, std::span<const Thing> from) {
    to.assign(from.begin(), from.end());
    std::ranges::sort(to, [](const Thing& a, const Thing& b) { return numbers_of(a) < numbers_of(b); });
}

}  // namespace engine
