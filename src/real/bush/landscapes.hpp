// Which of Victoria's landscapes a place has: what would grow there by its rain, its height, the sea, the rivers and the rock.
// The map says where forest, scrub or fields are; this says of what kind they are. It knows nothing of tiles, so both regions
// of a border get the same answer. Neighbouring landscapes mix over some hundred blocks instead of meeting in a line.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace real::bush {

enum class Landscape : std::uint8_t {
    mallee,            // red sand, many-stemmed gums, spinifex: the north-west
    wheat_plain,       // the Wimmera: flat, dry, black box here and there
    box_ironbark,      // the goldfields: black trunks on bare stony ground
    red_gum,           // floodplains of the Murray, the Goulburn and others
    volcanic_plain,    // the western plains: grass, stones, few trees
    grassy_woodland,   // round Melbourne and most of the lower country
    foothill_forest,   // stringybark and messmate with bracken
    mountain_ash,      // the tallest trees, tree ferns under them
    alpine_ash,        // straight trunks below the snow gums
    snow_gum,
    alpine,            // heath and grass above the trees
    coast_heath,       // tea-tree, banksia, low heath
};
inline constexpr int kLandscapes = 12;
std::string_view name_of(Landscape landscape);

enum class Rock : std::uint8_t { shale, granite, sandstone, limestone, basalt, trachyte, ironstone };

struct Climate {
    float rain = 0;      // millimetres in a year
    float to_sea = 0;    // blocks, to about half a kilometre
    float river = 0;     // 1 beside one of the great inland rivers, 0 beyond its floodplain
    float lava = 0;      // above 0 on the volcanic plains
    float gold = 0;      // above 0 on the goldfields
};

// For a piece of the world: the coarse facts at the corners of large squares, worked out once.
class Landscapes {
public:
    Landscapes(int x0, int z0, int x1, int z1);  // the last ones included
    Climate climate(double x, double z) const;
    // `height` is the bare land's, in metres above the sea.
    Landscape at(double x, double z, double height) const;

private:
    int first_x_, first_z_, wide_, high_;
    std::vector<Climate> corners_;
};

// The one question, for a single point.
Landscape landscape_at(double x, double z, double height);
Rock rock_at(double x, double z);
// Where the sea has cut the land off straight: the coast at Port Campbell with its stacks. 1 there, and
// falling to 0 along the coast at both ends, so that the cliffs sink into the slopes beyond.
double steepness(double x, double z);
inline bool steep_coast(double x, double z) { return steepness(x, z) > 0; }

}  // namespace real::bush
