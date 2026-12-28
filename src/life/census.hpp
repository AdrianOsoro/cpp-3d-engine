// The blocks that make a sound, give light or tell what kind of place a chunk is. The server is asked where they are, so
// that everything anyone builds is heard and seen without the simulation having to know how it was built.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace census {

// Which of the blocks with a name count; the numbers of FIND_BLOCKS in PROTOCOL.md.
enum class Where : std::uint8_t { anywhere, open_above, sheet, open_below, in_room };

enum Kind : std::uint8_t {
    bells, water, falls, leaves, hearths, cakes, scaffolds, sand, beds, soft_floor, big_smoke, stones,
    sea_lamps, lanterns, warm_lamps, glass,
    kinds
};

struct Sought {
    std::string_view names;  // separated by |; *_leaves means every name with that end
    Where where;
    int most;                // places given back; the number is always complete
};

// In the order of Kind.
inline constexpr std::array<Sought, kinds> sought{{
    {"bell", Where::anywhere, 4},
    {"water", Where::open_above, 12},
    {"water", Where::sheet, 16},
    {"*_leaves", Where::open_below, 16},
    {"smoker|furnace", Where::anywhere, 4},
    {"cake", Where::anywhere, 4},
    {"scaffolding", Where::open_above, 6},
    {"sand|red_sand", Where::open_above, 2},
    {"*_bed", Where::anywhere, 2},
    {"lime_terracotta|light_blue_terracotta", Where::open_above, 2},  // the soft floor of a playground
    {"campfire", Where::open_above, 8},
    {"stone|andesite|snow_block", Where::open_above, 2},              // bare rock: mountains
    {"sea_lantern", Where::in_room, 256},
    {"lantern", Where::in_room, 96},
    {"glowstone|shroomlight|*_froglight", Where::in_room, 96},
    {"*glass|*glass_pane", Where::anywhere, 512},
}};

}  // namespace census
