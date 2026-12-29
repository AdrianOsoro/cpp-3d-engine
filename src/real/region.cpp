#include "real/region.hpp"

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "real/bush/bush.hpp"
#include "real/fences.hpp"
#include "real/freeways.hpp"
#include "real/green.hpp"
#include "real/hollow.hpp"
#include "real/rails.hpp"
#include "real/railway.hpp"
#include "real/streets.hpp"

#if __has_include("real/buildings.hpp")
#include "real/buildings.hpp"
#endif

namespace real {

void build_real_region(World& world, const Tile& tile, const TileLines& lines) {
    const Survey s = survey(tile);
    const Ground ground = shape_ground(s);
    lay_land(world, ground);
    lay_areas(world, ground);
    const bush::Bush bush(ground);
    bush.lay(world);
    lay_streets(world, ground);
    lay_tunnels(world, ground);
#if __has_include("real/buildings.hpp")
    const auto field = build_buildings(world, tile);
#endif
    lay_bridges(world, ground);
    build_lines(world, ground, lines);
    bush.plant(world);
    plant_trees(world, ground, bush);
    furnish_streets(world, ground);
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
