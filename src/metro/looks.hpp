// The materials of each kind of city. A city's character decides what its towers, homes and public buildings are made of.
#pragma once

#include <vector>

#include "metro/houses.hpp"
#include "metro/kit.hpp"
#include "metro/tower.hpp"

namespace metro {

struct CityLooks {
    Character character;
    std::vector<TowerLook> towers;
    std::vector<TowerLook> flats;
    std::vector<HouseLook> houses;
    std::vector<Shell> civic;  // public buildings take turns with these
    Mix asphalt, pavement, lawn;
    std::string trim;          // stairs and slab family for small things
};

CityLooks looks_of(World& world, Character character, Climate climate);

}  // namespace metro
