#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "metro/kit.hpp"

namespace metro {

enum class Outline : std::uint8_t { box, chamfered, round, stepped, ell, notched, podium };
enum class Inside : std::uint8_t { offices, flats };
// How the walls get their depth.
enum class Facade : std::uint8_t {
    ribbon,   // long windows between ledges
    curtain,  // glass behind thin upright fins
    punched,  // windows set one block back in a heavy wall
    frame,    // a grid of beams standing in front of the glass
    deco,     // tall piers with dark panels between
    arches    // set-back windows under small arches, some behind lattice
};
enum class Crown : std::uint8_t { parapet, screen, spire, pyramid, dome, tank, helipad, garden, tiers };

struct TowerLook {
    Mix wall;             // piers and corners
    std::string band;     // the edge of every floor
    std::string window;
    std::string frame;    // whatever stands proud of the wall
    std::string panel;    // under the windows
    std::string trim;     // stairs family for ledges, sills and arches
    std::string roof;     // stairs family for pyramids
    std::string dome;     // full block for domes and the tips of pyramids
    std::string rail;     // balconies and terraces
    std::string planks;   // floors of homes
    Facade facade;
    int bay;              // from one pier to the next
    std::vector<Crown> crowns;
    bool planted = false;  // greenery on balconies
};

struct TowerPlan {
    int floors;
    Outline outline;
    Inside inside;
    bool shops_below;
    bool balconies;
    Crown crown;
    bool open_behind = true;  // false where another building stands close behind: shops there open from the hall
};

// A building of stacked floors that fills its plot: lit, furnished rooms, one staircase to every floor and the roof,
// shops or a hall at street level. The front door faces the plot's front.
void build_tower(const Kit& kit, const TowerPlan& plan, const TowerLook& look, Rng rng);

}  // namespace metro
