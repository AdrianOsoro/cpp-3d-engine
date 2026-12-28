#include "real/landmarks/gold_town.hpp"

#include <algorithm>
#include <array>

#include "core/noise.hpp"
#include "real/shapes.hpp"

namespace real {

// The streets of the gold town are of dirt.
void lay_gold_town(World& world, const Ground& ground) {
    const auto& areas = ground.survey->tile->areas;
    const auto town = std::ranges::find(areas, "Sovereign Hill", &Area::name);
    if (town == areas.end()) {
        return;
    }
    const BlockId dirt = world.id("packed_mud"), rough = world.id("coarse_dirt"), low = world.id("mud_brick_slab");
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const Cover cover = ground.cover.at(x, z);
            if ((cover != Cover::road && cover != Cover::lane && cover != Cover::path && cover != Cover::footpath && cover != Cover::kerb) || !inside(town->outline, {x + 0.5, z + 0.5})) {
                continue;
            }
            const int y = kSea + Ground::floor_half(ground.top.at(x, z) + 1);
            for (const int at : {y, y - 1}) {
                const std::string_view was = world.state(world.get(x, at, z));
                if (was.starts_with("gray_concrete") || was.starts_with("light_gray_concrete") || was.starts_with("white_concrete")) {
                    world.set(x, at, z, was.contains("slab") ? low : hash_at(0x601d, x, 0, z) % 4 == 0 ? rough : dirt);
                    break;
                }
            }
        }
    }
}

}  // namespace real
