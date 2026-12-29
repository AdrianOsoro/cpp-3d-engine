// Whether all land round a place is in memory, or known not to exist. A game that is to be repeatable makes a step only then:
// land that is still to come is a wall, and when it comes depends on the disk.
#pragma once

#include <cmath>

#include "engine/view/world_loader.hpp"

namespace engine {

// Metres round the eyes: farther than anyone reaches, moves or changes something in one step.
inline constexpr double kSurelyKnown = 16;

inline bool is_known(const WorldLoader& loader, Place middle, double metres) {
    for (const double x : {middle.x - metres, middle.x, middle.x + metres}) {
        for (const double z : {middle.z - metres, middle.z, middle.z + metres}) {
            const auto section = [](double metres_from_middle) { return static_cast<int>(std::floor(metres_from_middle / kSectionEdge)); };
            if (!loader.ends_at({x, middle.y, z}) && loader.near_section({section(x), section(middle.y), section(z)}) == nullptr) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace engine
