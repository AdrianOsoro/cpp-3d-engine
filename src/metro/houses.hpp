#pragma once

#include <cstdint>
#include <string>

#include "metro/kit.hpp"

namespace metro {

enum class RoofKind : std::uint8_t {
    terrace,   // flat and lived on, with a stair up to it
    along,     // a ridge along the street
    facing     // a gable towards the street
};

struct HouseLook {
    Mix wall;
    std::string upper;     // walls upstairs
    std::string accent;    // corners and edges
    std::string trim;      // stairs family for sills and canopies
    std::string roof;      // stairs family; the same block without "_stairs" need not exist
    std::string roof_full; // full block for the ridge
    std::string glass;
    std::string wood;      // doors and fences
    RoofKind kind;
    bool planted = false;  // a green roof
    bool arched = false;   // small arches over the openings
};

// A two-storey house with garage, garden and furnished rooms on one plot; its drive leads to the street in front.
void build_villa(const Kit& kit, const HouseLook& look, std::uint64_t seed);

}  // namespace metro
