// Small shape helpers the landmarks share.
#pragma once

#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/world.hpp"

// The nearest straight direction from (x, z) towards (cx, cz).
constexpr Dir towards(int x, int z, int cx, int cz) {
    const int a = cx - x, b = cz - z;
    return (a < 0 ? -a : a) > (b < 0 ? -b : b) ? (a > 0 ? Dir::east : Dir::west) : (b > 0 ? Dir::south : Dir::north);
}

inline std::string stairs(std::string_view family, Dir facing, bool top = false) {
    return std::format("{}_stairs[facing={},half={}]", family, name_of(facing), top ? "top" : "bottom");
}

// Walkable steps of half a block each round a closed ring of cells, from the floor at `y` up to `top`.
void wind_stair(World& world, const std::vector<std::pair<int, int>>& ring, int y, int top, std::string_view slab);
// Floors the ring at `level`, leaving out the cells where someone on that stair needs the space.
void floor_round_stair(World& world, const std::vector<std::pair<int, int>>& ring, int y, int top, int level, BlockId block);
// The cells just inside a rectangle's edge, in order, starting at its north-west corner.
std::vector<std::pair<int, int>> rectangle_ring(int x0, int z0, int x1, int z1);
// A straight flight going up in one direction, `width` blocks wide, one block per step, with headroom cleared.
void flight(World& world, int x, int y, int z, Dir up, int steps, int width, std::string_view family, const Mix& below);
