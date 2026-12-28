// Beyond the river: the gold-topped Eureka Tower, the concert hall and the theatres under their white spire.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "melbourne/houses.hpp"
#include "melbourne/quarters.hpp"
#include "metro/tower.hpp"

namespace melbourne {

namespace {

using metro::Kit;

constexpr int kLobby = metro::kLobby, kStorey = metro::kStorey;

void eureka(const Town& t) {
    const Block plot{207, 449, 229, 471};
    constexpr int kFloors = 34, kGoldFrom = kLobby + (kFloors - 9) * kStorey, kTop = kLobby + (kFloors - 1) * kStorey;
    const metro::TowerLook look{Mix(t.id("white_concrete")), "light_blue_concrete", "blue_stained_glass", "white_concrete", "light_blue_stained_glass", "smooth_quartz", "smooth_quartz", "smooth_quartz",
                                "glass_pane", "birch_planks", metro::Facade::curtain, 6, {metro::Crown::parapet}};
    metro::build_tower(t.kit({plot.x0 + 1, plot.z0 + 1, plot.x1 - 1, plot.z1 - 1}, Dir::north), {kFloors, metro::Outline::notched, metro::Inside::flats, true, false, metro::Crown::parapet}, look, Rng(0xe0e));
    // The ten highest floors are clad in gold, and a red line runs down from them.
    const BlockId glass = t.id(look.window), panel = t.id(look.panel), band = t.id(look.band), frame = t.id(look.frame);
    for (int h = kGoldFrom; h <= kTop + 8; ++h) {
        for (int z = plot.z0; z <= plot.z1; ++z) {
            for (int x = plot.x0; x <= plot.x1; ++x) {
                const bool outside = x < plot.x0 + 3 || x > plot.x1 - 3 || z < plot.z0 + 3 || z > plot.z1 - 3;
                const BlockId was = t.get(x, h, z);
                if (outside && (was == glass || was == panel)) {
                    t.set(x, h, z, "yellow_stained_glass");
                } else if (outside && (was == band || was == frame)) {
                    t.set(x, h, z, "gold_block");
                }
            }
        }
    }
    for (int h = kGoldFrom - 34; h < kGoldFrom; ++h) {
        for (int z = plot.z0; z <= plot.z1; ++z) {
            for (int x = plot.x1 - 3; x <= plot.x1; ++x) {
                if (std::abs(z - (plot.z0 + 6)) <= 0 && (t.get(x, h, z) == frame || t.get(x, h, z) == band)) {
                    t.set(x, h, z, "red_concrete");
                }
            }
        }
    }
    t.spot("Eureka Tower door", 218, 0, plot.z0 - 1);
}

struct Drum {
    int cx, cz;
    double radius;
    double from(int x, int z) const { return std::hypot(x - cx, z - cz); }
    double turn(int x, int z) const { return (std::atan2(z - cz, x - cx) + std::numbers::pi) / (2 * std::numbers::pi); }
};

// Hamer Hall: a heavy round building in sandstone colour with glass foyers towards the river.
void concert_hall(const Town& t) {
    constexpr Drum d{274, 453, 11.4};
    constexpr int kHigh = 13;
    const Mix wall = t.world().mix({{"smooth_sandstone", 4}, {"cut_sandstone", 2}, {"white_terracotta", 1}});
    for (int z = d.cz - 12; z <= d.cz + 12; ++z) {
        for (int x = d.cx - 12; x <= d.cx + 12; ++x) {
            const double r = d.from(x, z);
            if (r > d.radius) {
                continue;
            }
            const int bay = static_cast<int>(d.turn(x, z) * 36);
            t.clear(x, 1, z, x, kHigh + 3, z);
            t.set(x, 0, z, r > d.radius - 3 ? "polished_granite" : "red_wool");
            t.set(x, kHigh, z, r < 9 && (x + z) % 4 == 0 && (x - z) % 4 == 0 ? "sea_lantern" : "smooth_sandstone");
            t.set(x, kHigh + 1, z, r > d.radius - 1.2 ? "smooth_sandstone" : "light_gray_concrete");
            if (r > d.radius - 1.2) {
                const bool foyer = z < d.cz - 3;
                for (int h = 1; h < kHigh; ++h) {
                    t.set(x, h, z, foyer && h != 6 && bay % 3 != 0 ? Mix(t.id("light_gray_stained_glass")) : h == 6 ? Mix(t.id("brown_terracotta")) : wall);
                }
            } else if (r < 8 && z > d.cz + 3) {
                t.set(x, 1, z, "stripped_dark_oak_log[axis=x]");  // the stage
                if (z > d.cz + 5) {
                    t.box(x, 2, z, x, 7 + (x + 100) % 3, z, x % 2 == 0 ? "waxed_cut_copper" : "dark_oak_planks");
                }
            } else if (r < 8 && z < d.cz + 2 && z >= d.cz - 5 && std::abs(x - d.cx) > 1 && (z - d.cz) % 2 == 0) {
                t.set(x, 1, z, stair("red_wool", Dir::north));
            }
        }
    }
    for (int i = -1; i <= 1; ++i) {
        t.clear(d.cx + i, 1, d.cz - 12, d.cx + i, 4, d.cz - 9);
        t.box(d.cx + i, 5, d.cz - 13, d.cx + i, 5, d.cz - 12, slab("smooth_sandstone", true));
    }
    t.spot("concert hall", d.cx, 0, d.cz - 1);
}

// The theatres lie low under a skirt of white lattice that sweeps up into the spire.
void arts_centre(const Town& t) {
    constexpr Drum d{274, 480, 12.6};
    constexpr int kHall = 8, kSpire = 86;
    const BlockId white = t.id("white_concrete");
    for (int z = d.cz - 13; z <= d.cz + 13; ++z) {
        for (int x = d.cx - 13; x <= d.cx + 13; ++x) {
            const double r = d.from(x, z);
            if (r > d.radius) {
                continue;
            }
            const int bay = static_cast<int>(d.turn(x, z) * 40);
            t.clear(x, 1, z, x, kHall + 3, z);
            t.set(x, 0, z, r > 9.5 ? "polished_andesite" : "purple_wool");
            t.set(x, kHall, z, r < 11 && (x + z) % 4 == 0 && (x - z) % 4 == 0 ? "sea_lantern" : "light_gray_concrete");
            if (r > d.radius - 1.2) {
                t.box(x, 1, z, x, kHall - 1, z, bay % 4 == 0 ? "smooth_sandstone" : "brown_stained_glass");
            } else if (r < 9 && z > d.cz + 4) {
                t.set(x, 1, z, "stripped_dark_oak_log[axis=x]");
                if (z == d.cz + 5 && std::abs(x - d.cx) > 4) {
                    t.box(x, 2, z, x, kHall - 1, z, "red_wool");  // curtains
                }
            } else if (r < 9 && z < d.cz + 3 && z > d.cz - 6 && std::abs(x - d.cx) > 1 && (z - d.cz) % 2 == 0) {
                t.set(x, 1, z, stair("purple_wool", Dir::north));
            }
        }
    }
    // Two sets of tubes wind round it in opposite ways and cross each other: a skirt below, soon narrow, then a needle.
    const auto radius = [](double h) { return 11.6 * std::exp(-h / 8.0) + 1.9 * (1 - h / kSpire); };
    for (const int way : {-1, 1}) {
        for (int n = 0; n < 9; ++n) {
            for (double h = 0; h <= 34; h += 0.12) {
                const double a = n * 2 * std::numbers::pi / 9 + way * h * 0.085, r = radius(h);
                t.fill(d.cx + static_cast<int>(std::lround(std::cos(a) * r)), kHall + 1 + static_cast<int>(h), d.cz + static_cast<int>(std::lround(std::sin(a) * r)), white);
            }
        }
    }
    for (int h = 18; h <= kSpire; ++h) {
        const int r = h < 50 ? 1 : 0;
        for (int dx = -r; dx <= r; ++dx) {
            for (int dz = -r; dz <= r; ++dz) {
                if (std::abs(dx) + std::abs(dz) < 2) {
                    t.set(d.cx + dx, kHall + 1 + h, d.cz + dz, white);
                }
            }
        }
    }
    t.box(d.cx, kHall + 1, d.cz, d.cx, kHall + 18, d.cz, white);
    t.box(d.cx, kHall + 2 + kSpire, d.cz, d.cx, kHall + 5 + kSpire, d.cz, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    for (int i = -1; i <= 1; ++i) {
        t.clear(d.cx + 10, 1, d.cz + i, d.cx + 13, 4, d.cz + i);
        t.clear(d.cx + i, 1, d.cz - 13, d.cx + i, 4, d.cz - 10);
    }
    t.spot("theatre", d.cx, 0, d.cz - 1);
}

// The long riverside building with restaurants under awnings, hotels above it, and tall flats towards City Road.
void riverside(const Town& t) {
    using metro::RoomKind;
    int n = 0;
    for (int x = 137; x <= 185; x += 16) {
        const std::uint64_t own = 0x50 + static_cast<std::uint64_t>(n) * 3;
        // Pale stone and dark glass all along, with only the shops different.
        build_shophouse(t.kit({x, 447, x + 15, 460}, Dir::north), {3, 2, n % 2 == 0 ? RoomKind::cafe : RoomKind::bakery, true, false}, shop_look(t, n % 2 == 0 ? 2 : 6), own);
        ++n;
    }
    const metro::TowerLook hotel{Mix(t.id("smooth_sandstone")), "smooth_quartz", "brown_stained_glass", "smooth_sandstone", "brown_terracotta", "smooth_sandstone", "smooth_sandstone", "gold_block", "glass_pane", "dark_oak_planks",
                                 metro::Facade::ribbon, 6, {metro::Crown::screen}};
    const metro::TowerLook glass{Mix(t.id("gray_concrete")), "gray_concrete", "cyan_stained_glass", "polished_deepslate", "cyan_terracotta", "polished_deepslate", "polished_deepslate", "polished_deepslate", "glass_pane", "birch_planks",
                                 metro::Facade::curtain, 4, {metro::Crown::screen}};
    const metro::TowerLook white{Mix(t.id("white_concrete")), "white_concrete", "blue_stained_glass", "white_concrete", "light_gray_concrete", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks",
                                 metro::Facade::frame, 5, {metro::Crown::garden}, true};
    struct Plan {
        Block b;
        int floors;
        const metro::TowerLook& look;
        metro::Outline outline;
        Dir front;
    };
    const Plan towers[]{{{138, 466, 160, 491}, 23, hotel, metro::Outline::round, Dir::south}, {{165, 468, 184, 491}, 17, glass, metro::Outline::chamfered, Dir::south},
                        {{189, 474, 206, 492}, 27, white, metro::Outline::box, Dir::south},   {{233, 449, 256, 470}, 20, white, metro::Outline::notched, Dir::north},
                        {{211, 475, 232, 492}, 13, glass, metro::Outline::stepped, Dir::south}, {{237, 474, 257, 492}, 16, hotel, metro::Outline::box, Dir::south}};
    for (const Plan& p : towers) {
        metro::build_tower(t.kit({p.b.x0 + 1, p.b.z0 + 1, p.b.x1 - 1, p.b.z1 - 1}, p.front), {p.floors, p.outline, metro::Inside::flats, true, false, p.look.crowns[0]}, p.look, Rng(0x5b + static_cast<std::uint64_t>(p.b.x0)));
    }
    // Everything between is paved.
    for (int z = 442; z <= 493; ++z) {
        for (int x = 135; x <= 288; ++x) {
            if (t.world().state(t.get(x, 0, z)).contains("grass_block") && t.empty(x, 1, z)) {
                t.set(x, 0, z, t.bluestone);
            }
        }
    }
    // Black towers along the water that spit fire at night.
    for (int x = 142; x <= 198; x += 14) {
        if (from_water(x, 439) > 0.9 && t.empty(x, 1, 439)) {
            t.box(x, 1, 439, x, 6, 439, "polished_blackstone");
            t.set(x, 7, 439, "shroomlight");
        }
    }
}

}  // namespace

void build_south(const Town& t) {
    riverside(t);
    eureka(t);
    concert_hall(t);
    arts_centre(t);
}

}  // namespace melbourne
