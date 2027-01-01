// The six sides of a box whose edges lie along the axes: of a cell, of a model's box, and the six ways from which light is measured.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace engine {

// x runs east, y up, z south. A side's opposite differs in the lowest bit only, and side / 2 is its axis.
enum class Side : std::uint8_t { east, west, up, down, south, north };
inline constexpr std::array kSides{Side::east, Side::west, Side::up, Side::down, Side::south, Side::north};
constexpr std::size_t index_of(Side side) { return static_cast<std::size_t>(side); }
constexpr Side opposite(Side side) { return static_cast<Side>(static_cast<std::uint8_t>(side) ^ 1); }
constexpr int axis_of(Side side) { return static_cast<int>(side) / 2; }
constexpr bool is_positive(Side side) { return (static_cast<unsigned>(side) & 1) == 0; }

// Places on a side are measured along two of the axes, u and v: z and y on the east and west sides, x and z on the upper and
// lower ones, x and y on the south and north ones.
constexpr int u_axis_of(Side side) { return axis_of(side) == 0 ? 2 : 0; }
constexpr int v_axis_of(Side side) { return axis_of(side) == 1 ? 2 : 1; }

}  // namespace engine
