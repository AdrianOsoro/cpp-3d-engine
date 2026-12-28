// What a kind of building is made of and how it is put together. Styles are data; house.cpp turns them into blocks.
#pragma once

#include <string>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"

enum class Trade { townhouse, merchant, mansion, workshop, warehouse, tavern, shack, watchtower, chapterhouse, netloft };
enum class Roof { gable, hip, mansard };
enum class Pitch { shallow, normal, steep };

struct Materials {
    Mix base;               // ground floor walls
    Mix wall;               // upper walls
    std::string base_stairs, base_slab, base_wall;
    std::string post;       // corner posts and frames; a log or pillar with an axis
    std::string trim_stairs, trim_slab;
    std::string planks;     // floors and furniture
    std::string wood;       // prefix such as "oak", for doors, fences and trapdoors
    Mix roof;
    std::string roof_stairs, roof_slab;
    std::string roof_trim_stairs, roof_trim_slab;
    std::string glass = "glass_pane";
};

struct Style {
    Trade trade;
    Materials materials;
    int min_floors = 2;
    int max_floors = 3;
    int ground_height = 5;  // from one floor to the next
    int upper_height = 4;
    bool jetty = false;     // upper floors lean out over the street
    bool timber = false;    // shows its frame
    bool crooked = false;
    bool cellar = false;    // a store under the house; only where nothing else is underground
    bool mending = false;   // half its roof is off, with the rafters showing
    double shutters = 0.5;
    double flowers = 0.4;
    double balconies = 0.1;
    std::vector<Roof> roofs{Roof::gable};
    Pitch pitch = Pitch::normal;
};

// The styles of a district, for lots of this size.
std::vector<Style> styles_for(World& world, District district, int width, int depth);
