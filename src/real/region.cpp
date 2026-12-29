#include "real/region.hpp"

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "real/fences.hpp"
#include "real/freeways.hpp"
#include "real/gardens.hpp"
#include "real/green.hpp"
#include "real/hollow.hpp"
#include "real/laneways.hpp"
#include "real/landmarks/statues.hpp"
#include "real/rails.hpp"
#include "real/railway.hpp"
#include "real/streets.hpp"

#if __has_include("real/buildings.hpp")
#include "real/buildings.hpp"
#endif

namespace real {

void build_real_region(World& world, const Tile& tile, const TileLines& lines) {
    const Survey s = survey(tile);
    Ground ground = shape_ground(s);
    lay_land(world, ground);
    lay_areas(world, ground);
    lay_streets(world, ground);
    lay_tunnels(world, ground);
#if __has_include("real/buildings.hpp")
    const auto field = build_buildings(world, tile);
#endif
    lay_bridges(world, ground);
    build_lines(world, ground, lines);
    const std::vector<statues::Statue> works = statues::raise_statues(world, ground);
    plant_trees(world, statues::ground_for_trees(ground, works));
    statues::free_from_trees(world, works);
    furnish_streets(world, ground);
    laneways::dress_laneways(world, ground);
    gardens::plant_gardens(world, ground);
    dress_rails(world, ground);
    clear_railway(world, ground);
    dress_freeways(world, ground);
    string_power_lines(world, ground, lines);
#if __has_include("real/buildings.hpp")
    mend_shop_signs(world, tile, *field);
#endif
    hollow_out(world);
    connect_blocks(world);
    settle_plants(world);
}

}  // namespace real
