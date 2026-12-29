// Whether all land round a place is in memory, or known not to exist. A game that is to be repeatable makes a step only then:
// land that is still to come is a wall, and when it comes depends on the disk. The loader of such a game needs a WorldSave too:
// without one a region forgets its changes when it is let go, and when that happens depends on the threads.
#pragma once

#include <cmath>
#include <stdexcept>

#include "engine/view/world_loader.hpp"

namespace engine {

// Metres: farther than anyone reaches, moves or changes something in one step. Round the eyes of a player who is alone, and so
// much more than Creatures::farthest() if there are others. LoadRules::full_detail has to reach further than that.
inline constexpr double kSurelyKnown = 16;

// Regions come and go as a whole and are much wider than `metres` (kRegionEdge), so nine points tell it for all between them.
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

// Throws std::runtime_error if the game of this loader could not be repeated, however carefully its steps are written down.
inline void check_repeatable(const WorldLoader& loader) {
    if (loader.save() == nullptr) {
        throw std::runtime_error("a game without a save cannot be recorded: its land forgets what was changed as soon as it is let go");
    }
}

}  // namespace engine
