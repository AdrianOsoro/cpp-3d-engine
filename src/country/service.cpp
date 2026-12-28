// Rest areas beside the freeways, and the small fuel stations of the villages.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/site.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kHalf = static_cast<int>(kServiceHalf);
constexpr int kFar = static_cast<int>(kServiceFar);
constexpr int kStrip = 14;    // the first row beyond the freeway's barrier
constexpr int kLaneEdge = 28; // and beyond the lane through the area

Dir dir_along(double x, double z) { return std::abs(x) > std::abs(z) ? (x > 0 ? Dir::east : Dir::west) : (z > 0 ? Dir::south : Dir::north); }

void tree(const Plot& plot, int u, int v, Tree kind, Rng& rng) {
    plot.put(u, 0, v, "grass_block[snowy=false]");
    grow_tree(plot.world(), plot.x(u, v), plot.y() + 1, plot.z(u, v), kind, Rng(rng.bits()));
}

void build_side(const Site& site, const Plot& plot, bool main_side, bool bridge, Rng rng) {
    World& w = plot.world();
    static constexpr std::array kBrands{"red_concrete", "green_concrete", "blue_concrete", "orange_concrete", "yellow_concrete"};
    const std::string_view brand = kBrands[static_cast<std::size_t>(rng.pick(0, 4))];
    const Mix asphalt = w.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}}), walk = w.mix({{"smooth_stone", 4}, {"light_gray_concrete", 2}}), grass = w.mix({{"grass_block[snowy=false]", 1}});
    site.pave(plot, -kHalf, kStrip, kHalf, 20, grass);
    site.pave(plot, -kHalf, kLaneEdge, kHalf, kFar, asphalt);
    // Cars turn off the lane anywhere on this side.
    plot.box(-kHalf + 3, 0, kLaneEdge - 2, kHalf - 3, 0, kLaneEdge - 1, asphalt);
    // A hedge and trees keep the freeway out of sight.
    for (int u = -kHalf + 2; u <= kHalf - 2; ++u) {
        if (!bridge || std::abs(u + 5) > 10) {
            plot.put(u, 1, kStrip + 1, "azalea_leaves[persistent=true]");
            if ((u + 100) % 14 == 0) {
                tree(plot, u, 18, Tree::birch, rng);
            }
        }
    }
    price_sign(plot.at(-kHalf + 2, 0, 16), brand);

    fuel_canopy(plot.at(-42, 0, 30), brand);
    // Lorries at the back, then the way round to them.
    for (int i = 0; i < 4; ++i) {
        const int v = 47 + i * 5;
        for (int u = -46; u <= -28; ++u) {
            plot.put(u, 0, v, "white_concrete");
        }
        if (i < 3 && rng.chance(0.75)) {
            parked_truck(plot.at(-45, 0, v + 1), car_colour(rng));
        }
    }
    if (rng.chance(0.7)) {
        parked_coach(plot.at(-24, 0, 60), car_colour(rng));
    }

    // Cars, in two rows with a lane between them.
    parking_row(plot.at(-8, 0, 30), 13, 0.55, rng);
    parking_row(plot.at(-8, 0, 41), 13, 0.5, rng);
    for (const int u : {-9, 18, 45}) {
        lamp_post(plot.at(u, 0, 37), 6, Way::ahead);
    }
    // Chargers for electric cars at the end of the near row.
    for (int i = 9; i < 13; ++i) {
        plot.put(-8 + i * 4 + 2, 1, 29, "white_concrete");
        plot.put(-8 + i * 4 + 2, 2, 29, "lime_concrete");
        plot.put(-8 + i * 4 + 2, 0, 33, "lime_concrete");
    }

    site.pave(plot, -10, 47, kHalf, kFar, walk);
    const HallLook look{"white_concrete", "gray_concrete", "polished_andesite", std::string(brand)};
    if (main_side) {
        glass_hall(plot.at(-8, 0, 51), 20, 15, 4, look);
        furnish_shop(plot.at(-8, 0, 51), 20, 15);
        glass_hall(plot.at(14, 0, 51), 22, 15, 4, {"smooth_sandstone", "stripped_dark_oak_wood", "dark_oak_planks", "waxed_cut_copper"});
        furnish_restaurant(plot.at(14, 0, 51), 22, 15);
        for (int u = 16; u <= 32; u += 5) {
            picnic_table(plot.at(u, 0, 47));
        }
    } else {
        glass_hall(plot.at(-8, 0, 53), 18, 12, 4, look);
        furnish_shop(plot.at(-8, 0, 53), 18, 12);
        // A field to stretch your legs in.
        site.pave(plot, 13, 50, 34, kFar - 1, grass);
        plot.box(16, 1, 54, 22, 1, 54, "oak_fence");
        plot.box(18, 2, 58, 18, 4, 58, "oak_fence");  // a swing
        plot.box(24, 2, 58, 24, 4, 58, "oak_fence");
        plot.box(18, 1, 58, 18, 1, 58, "oak_fence");
        plot.box(24, 1, 58, 24, 1, 58, "oak_fence");
        for (int u = 18; u <= 24; ++u) {
            plot.put(u, 5, 58, plot.axis("stripped_oak_log", Way::ahead));
        }
        for (const int u : {20, 22}) {
            plot.put(u, 4, 58, "iron_chain[axis=y]");
            plot.put(u, 3, 58, "iron_chain[axis=y]");
            plot.put(u, 2, 58, "oak_slab[type=bottom]");
        }
        tree(plot, 30, 62, Tree::oak, rng);
        tree(plot, 15, 62, Tree::oak, rng);
    }
    glass_hall(plot.at(38, 0, 56), 11, 10, 3, {"white_concrete", "light_gray_concrete", "polished_diorite", "light_blue_concrete"});
    furnish_toilets(plot.at(38, 0, 56), 11, 10);
    litter_bin(plot.at(12, 0, 49));
    litter_bin(plot.at(36, 0, 49));
    bench(plot.at(-9, 0, 48, Way::left));
    bench(plot.at(8, 0, 48, Way::left));
    // The picnic corner.
    site.pave(plot, 38, 47, kHalf - 1, 53, grass);
    picnic_table(plot.at(40, 0, 49));
    picnic_table(plot.at(45, 0, 49));
    tree(plot, 48, 53, Tree::oak, rng);

    if (bridge) {
        // Half of a footbridge over the freeway: a stair in the strip beside it, then the deck to the middle.
        constexpr int kUp = 11, kDeckU = -2, kDeckEnd = 2;
        for (int h = 1; h <= kUp; ++h) {
            for (const int v : {16, 17, 18}) {
                const int u = kDeckU - kUp + h - 1;
                plot.box(u, 1, v, u, h - 1, v, "smooth_stone");
                plot.put(u, h, v, plot.facing("stone_brick_stairs", Way::ahead, "half=bottom"));
            }
            for (const int v : {15, 19}) {
                plot.box(kDeckU - kUp + h - 1, 1, v, kDeckU - kUp + h - 1, h, v, "smooth_stone");
                plot.put(kDeckU - kUp + h - 1, h + 1, v, "stone_brick_wall");
            }
        }
        plot.box(kDeckU, 1, 15, kDeckEnd, kUp, 19, "smooth_stone");
        for (int v = 0; v <= 19; ++v) {
            for (int u = kDeckU; u <= kDeckEnd; ++u) {
                const bool rail = u == kDeckU || u == kDeckEnd;
                plot.put(u, kUp, v, rail ? "gray_concrete" : "light_gray_concrete");
                const bool stair_end = u == kDeckU && v >= 16 && v <= 18;
                const bool closed = (rail && !stair_end) || v == 19;
                for (int h = kUp + 1; h <= kUp + 3; ++h) {
                    plot.put(u, h, v, closed ? (v % 4 == 0 ? "white_concrete" : "light_blue_stained_glass") : "air");
                }
                plot.put(u, kUp + 4, v, v % 6 == 3 && !rail ? "sea_lantern" : "white_concrete");
            }
        }
        // Stripes lead over the lane to the shops.
        for (int v = 21; v < kLaneEdge; ++v) {
            for (int u = kDeckU - kUp - 4; u <= kDeckU - kUp - 1; ++u) {
                if (v % 2 == 0) {
                    plot.put(u, 0, v, "white_concrete");
                }
            }
        }
    }
}

}  // namespace

void plan_service_area(Site& site) {
    const auto area = site.atlas.service_area(site.region_x(), site.region_z());
    if (!area) {
        return;
    }
    const RoadPoint& p = area->freeway.road->points[area->freeway.point];
    const std::uint64_t seed = hash_at(stream_seed(site.atlas.seed(), "service"), site.region_x(), 0, site.region_z());
    const bool both = area->lanes[0] && area->lanes[1];
    for (const int side : {0, 1}) {
        if (!area->lanes[static_cast<std::size_t>(side)]) {
            continue;
        }
        const Dir ahead = dir_along(side == 0 ? p.along_x : -p.along_x, side == 0 ? p.along_z : -p.along_z);
        const Plot plot(site.world, static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.height)), static_cast<int>(std::floor(p.z)), ahead);
        site.level(plot, -kHalf, kStrip, kHalf, kFar);
        site.later.push_back([&site, plot, both, side, seed] { build_side(site, plot, side == 0 || !both, both, Rng(seed + static_cast<std::uint64_t>(side))); });
    }
}

void plan_village_fuel(Site& site) {
    const auto village = site.atlas.village(site.region_x(), site.region_z());
    Rng rng(hash_at(stream_seed(site.atlas.seed(), "village fuel"), site.region_x(), 0, site.region_z()));
    if (!village || rng.chance(0.35)) {
        return;
    }
    constexpr int kLong = 34, kWide = 30, kOff = 6;
    for (const auto& road : site.roads.roads) {
        if (road->kind != RoadKind::paved) {
            continue;
        }
        for (std::size_t i = 10; i + 10 < road->points.size(); i += 4) {
            const RoadPoint& p = road->points[i];
            const double away = std::hypot(p.x - village->x, p.z - village->z);
            const bool straight = std::max(std::abs(p.along_x), std::abs(p.along_z)) > 0.985;
            if (away < 60 || away > 210 || !straight || p.carried != Carried::ground || std::abs(p.slope) > 0.05 || !site.inside(static_cast<int>(p.x), static_cast<int>(p.z))) {
                continue;
            }
            for (const int side : {1, -1}) {
                const Plot plot(site.world, static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.height)), static_cast<int>(std::floor(p.z)), dir_along(p.along_x * side, p.along_z * side));
                if (!site.is_free(plot, -kLong / 2, kOff + 2, kLong / 2, kOff + kWide, 5)) {
                    continue;
                }
                site.level(plot, -kLong / 2, 1, kLong / 2, kOff + kWide);
                const std::uint64_t own = rng.bits();
                site.later.push_back([&site, plot, own] {
                    Rng dice(own);
                    static constexpr std::array kBrands{"red_concrete", "green_concrete", "orange_concrete"};
                    const std::string_view brand = kBrands[static_cast<std::size_t>(dice.pick(0, 2))];
                    World& w = plot.world();
                    site.pave(plot, -kLong / 2, 1, kLong / 2, kOff + kWide, w.mix({{"gray_concrete", 5}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}}));
                    fuel_canopy(plot.at(-13, 0, kOff + 1), brand);
                    glass_hall(plot.at(-10, 0, kOff + 19), 16, 10, 4, {"bricks", "stripped_spruce_wood", "spruce_planks", std::string(brand)});
                    furnish_shop(plot.at(-10, 0, kOff + 19), 16, 10);
                    price_sign(plot.at(-kLong / 2 + 1, 0, kOff - 1), brand);
                    parked_car(plot.at(9, 0, kOff + 21), car_colour(dice));
                    parked_car(plot.at(-8, 0, kOff + 5), car_colour(dice));
                    litter_bin(plot.at(7, 0, kOff + 18));
                });
                return;
            }
        }
    }
}
