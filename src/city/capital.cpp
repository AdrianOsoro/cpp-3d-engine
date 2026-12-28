#include "city/capital.hpp"

#include <algorithm>
#include <vector>

#include "building/house.hpp"
#include "building/style.hpp"
#include "city/plan.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "detail/gardens.hpp"
#include "detail/nature.hpp"
#include "detail/stories.hpp"
#include "detail/streets.hpp"
#include "landmarks/landmarks.hpp"
#include "landmarks/mills.hpp"
#include "landmarks/underground.hpp"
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
    // Two of them have stories to tell: one has burnt down, and one has half its roof off.
    const auto pick = [&](District district, int smallest, std::uint64_t salt) {
        std::size_t best = plan.lots.size();
        for (std::size_t i = 3; i < plan.lots.size(); ++i) {  // the first may be mills
            const Lot& lot = plan.lots[i];
            const auto rank = [&](std::size_t k) { return hash_at(houses ^ salt, plan.lots[k].x0, 0, plan.lots[k].z0); };
            if (lot.district == district && std::min(lot.width(), lot.depth()) >= smallest && (best == plan.lots.size() || rank(i) < rank(best))) {
                best = i;
            }
        }
        return best;
    };
    const std::size_t burnt = pick(District::slums, 9, 1), mending = pick(District::crafts, 10, 2);
    std::vector<std::size_t> chosen;  // the style of each lot so far
    for (const Lot& lot : plan.lots) {
        Rng rng(hash_at(houses, lot.x0, lot.y, lot.z0));
        const std::vector<Style> styles = styles_for(world, lot.district, lot.width(), lot.depth());
        // The style that is seen least among the houses already standing close by, so neighbours differ.
        const std::size_t first = static_cast<std::size_t>(rng.pick(0, static_cast<int>(styles.size()) - 1));
        std::size_t choice = first;
        int fewest = 1000;
        for (std::size_t k = 0; k < styles.size(); ++k) {
            const std::size_t style = (first + k) % styles.size();
            int alike = 0;
            for (std::size_t i = 0; i < chosen.size(); ++i) {
                const Lot& other = plan.lots[i];
                const int gap = std::max({other.x0 - lot.x1, lot.x0 - other.x1, other.z0 - lot.z1, lot.z0 - other.z1});
                if (other.district == lot.district && chosen[i] == style && gap < 16) {
                    alike += gap < 5 ? 4 : 1;  // next door counts more than across the street
                }
            }
            if (alike < fewest) {
                fewest = alike;
                choice = style;
            }
        }
        chosen.push_back(choice);
        const std::size_t number = static_cast<std::size_t>(&lot - plan.lots.data());
        if (number == burnt) {
            burnt_house(world, lot, seed);
            continue;
        }
        Style style = styles[choice];
        style.mending = number == mending;
        build_house(world, lot, style, rng);
    }
    for (const Lot& lot : plan.lots) {
        close_gaps(world, lot);
    }
    build_underground(world, plan, seed);
    build_mill_wheels(world, plan);
    dress_streets(world, plan, seed);
    tell_stories(world, plan, seed);
    plant_gardens(world, plan, seed);
    plant_everything(world, plan, seed);
    settle_plants(world);
    connect_blocks(world);
    return plan;
}
