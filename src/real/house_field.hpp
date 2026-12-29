// Where a house stands on the ground.
#pragma once

#include "real/survey.hpp"

namespace real {

// Survey::built leaves out the houses that the map lets begin a metre or two above the ground, but the builders set those on
// the ground like all others (buildings.cpp). Statues and laneways must know them all.
inline Field<std::uint8_t> houses_of(const Survey& s) {
    constexpr float kOnTheGround = 3;
    Field<std::uint8_t> houses = s.built;
    for (const Building& b : s.tile->buildings) {
        if (b.from < kOnTheGround) {
            fill_outline(b.outline, s.x0, s.z0, kPad, [&](int x, int z) { houses.at(x, z) = 1; });
        }
    }
    return houses;
}

}  // namespace real
