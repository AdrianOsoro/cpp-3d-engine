// What a household or a firm likes and can pay for: the materials of all its furniture.
#pragma once

#include <cstdint>
#include <string>

namespace interior {

enum class Manner : std::uint8_t {
    modern,    // white, grey, one strong colour
    nordic,    // birch and pale wool
    classic,   // dark wood, deep colours
    loft,      // brick, iron and leather
    garden,    // cherry and bamboo, greens and pinks
    southern,  // terracotta, jungle wood, blues
    rustic     // villages and old towns: no machines, no screens
};
inline constexpr int kManners = 7;
enum class Wealth : std::uint8_t { poor, plain, rich };

struct Taste {
    Manner manner;
    Wealth wealth;
    std::string wood;      // chairs, tables, shelves
    std::string dark;      // a second wood for boards and beds
    std::string cloth;     // colour of sofas and beds
    std::string cloth2;    // colour of rugs
    std::string counter;   // stairs family of kitchen units
    std::string counter_block;
    std::string partition; // full block for the walls between rooms
    std::string wet_floor; // bathrooms and kitchens
    std::string light;     // under the ceiling
    std::string lamp;      // stands on tables
    std::string door;      // wood
    std::uint64_t key = 0; // equal only for equal tastes

    bool old() const { return manner == Manner::rustic; }
    bool rich() const { return wealth == Wealth::rich; }
    bool poor() const { return wealth == Wealth::poor; }
};

void seal(Taste& taste);  // sets the key; call it after changing anything by hand
Taste taste_for(Manner manner, Wealth wealth, std::uint64_t seed);

}  // namespace interior
