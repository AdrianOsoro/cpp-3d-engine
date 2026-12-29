// A shape made of boxes as a small flat picture, seen from the side: for what lies in the row, so that stairs, a slab and a fence of
// the same wood can be told apart.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/looks.hpp"

namespace engine {

struct FlatPart {  // in sixteenths of the cell, from the lower left corner
    std::uint8_t left = 0, bottom = 0, right = kFine, top = kFine;
    friend bool operator==(const FlatPart&, const FlatPart&) = default;
};

// One part for each box; the whole cell if there are none. Seen along x, where stairs that lead north or south show their steps. Only
// what is thin from there, as a ladder or a door is, is seen along z.
std::vector<FlatPart> side_view(std::span<const Box> boxes);

}  // namespace engine
