#include "country/biomes.hpp"

#include "aussie/area.hpp"
#include "country/relief.hpp"

void choose_biomes(World& w, const Atlas& atlas) {
    constexpr double kWarmFrom = 0.545;  // where acacias replace oaks
    for (int z = 0; z < region_size; z += biome::kCell) {
        for (int x = 0; x < region_size; x += biome::kCell) {
            const double gx = w.x0() + x + 2, gz = w.z0() + z + 2;
            if (aussie::here(gx, gz)) {
                w.biomes.set(x, z, aussie::colouring(gx, gz));
                continue;
            }
            // Uneven, so that no straight line shows where the climates meet.
            const double warm = atlas.warmth(gx, gz) + 0.03 * (noise2(atlas.seed() ^ 0x74, gx / 21, gz / 21) - 0.5);
            w.biomes.set(x, z, warm > kDryFrom ? biome::Kind::desert : warm > kWarmFrom ? biome::Kind::warm : warm < kColdFrom + 0.012 ? biome::Kind::cold : biome::Kind::mild);
        }
    }
}
