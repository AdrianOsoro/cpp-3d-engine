#include "country/region.hpp"

#include "city/capital.hpp"
#include "country/country.hpp"
#include "detail/street_light.hpp"
#include "metro/metro.hpp"

void generate_region(World& world, const Atlas& atlas, std::uint64_t seed) {
    const int x = world.x0() / region_size, z = world.z0() / region_size;
    if (x == 0 && z == 0) {
        generate_capital(world, seed);
    } else if (atlas.city(x, z)) {
        generate_metro(world, atlas);
        const int pavement = atlas.city(x, z)->ground;
        light_up_paving(world, [&](int, int) { return pavement; });
    } else {
        generate_country(world, atlas);
    }
}
