#include "city/capital.hpp"

#include "building/house.hpp"
#include "building/style.hpp"
#include "city/plan.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "detail/nature.hpp"
#include "detail/street_light.hpp"
#include "detail/streets.hpp"
#include "landmarks/landmarks.hpp"
#include "landmarks/walls.hpp"
#include "terrain/ground.hpp"
#include "terrain/land.hpp"

CityPlan generate_capital(World& world, std::uint64_t seed) {
    const Land land(seed);
    CityPlan plan = plan_city(land, seed);
    build_ground(world, plan, seed);
    build_city_wall(world, plan, seed);
    build_bridges(world, plan);
    build_market(world, plan, seed);
    build_harbour(world, plan, seed);
    build_cathedral(world, plan);
    build_castle(world, plan, seed);
    const std::uint64_t houses = stream_seed(seed, "houses");
    std::size_t last_style = 0;
    for (const Lot& lot : plan.lots) {
        Rng rng(hash_at(houses, lot.x0, lot.y, lot.z0));
        const std::vector<Style> styles = styles_for(world, lot.district, lot.width(), lot.depth());
        // Never the same style twice in a row, so neighbours differ.
        std::size_t choice = static_cast<std::size_t>(rng.pick(0, static_cast<int>(styles.size()) - 1));
        if (choice == last_style && styles.size() > 1) {
            choice = (choice + 1) % styles.size();
        }
        last_style = choice;
        build_house(world, lot, styles[choice], rng);
    }
    dress_streets(world, plan, seed);
    plant_everything(world, plan, seed);
    settle_plants(world);
    connect_blocks(world);
    light_up_paving(world, [&](int x, int z) { return is_road(plan.use(x, z)) && plan.deck(x, z) == 0 ? plan.ground(x, z) : -1; });
    return plan;
}
