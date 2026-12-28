#include "real/region.hpp"

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "real/green.hpp"
#include "real/hollow.hpp"
#include "real/rails.hpp"
#include "real/streets.hpp"

#if __has_include("real/buildings.hpp")
#include "real/buildings.hpp"
#endif

namespace real {

void build_real_region(World& world, const Tile& tile) {
    const Survey s = survey(tile);
    const Ground ground = shape_ground(s);
    lay_land(world, ground);
    lay_areas(world, ground);
    lay_streets(world, ground);
    lay_tunnels(world, ground);
#if __has_include("real/buildings.hpp")
    build_buildings(world, tile);
#endif
    lay_bridges(world, ground);
    plant_trees(world, ground);
    furnish_streets(world, ground);
    dress_rails(world, ground);
    hollow_out(world);
    connect_blocks(world);
    settle_plants(world);
}

}  // namespace real
