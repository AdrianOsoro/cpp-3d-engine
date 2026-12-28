// Where the freeway ends beside the capital: a park-and-ride, coach stands, and the stone gateway to the cobbled road
// that leads on to the old town's gate.
#include <array>
#include <cmath>

#include "country/groundwork.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kHalfRoad = 4;      // half of the capital's gate road, which this one continues
constexpr int kGateway = 17;      // blocks from the capital's edge to the near face of the gateway
constexpr int kDeep = 6;          // and through it
constexpr int kParkStart = kGateway + kDeep + 1, kParkEnd = 78;
constexpr int kHalfPark = kCapitalHalf;
constexpr int kCircle = 52, kCircleOuter = 14, kCircleInner = 7;  // the turning circle

// A round tower with battlements and a pointed roof.
void round_tower(const Plot& plot, int radius, int height, const Mix& stone) {
    for (int u = -radius - 1; u <= radius + 1; ++u) {
        for (int v = -radius - 1; v <= radius + 1; ++v) {
            const double d = std::hypot(u, v);
            if (d > radius + 1.3) {
                continue;
            }
            const bool wall = d > radius - 1.2 && d <= radius + 0.3;
            if (d <= radius + 0.3) {
                for (int h = -8; h <= height; ++h) {
                    if (h < 1 && plot.get(u, h, v) != air) {
                        continue;
                    }
                    const bool slit = wall && (u == 0 || v == 0) && h % 5 == 3;
                    plot.put(u, h, v, slit ? Mix(plot.world().id("light_gray_stained_glass")) : wall || h <= 0 || h == height || h == 6 ? stone : Mix(air));
                }
            }
            // A corbelled ring, then merlons.
            if (d > radius - 0.7) {
                plot.put(u, height, v, stone);
                plot.put(u, height + 1, v, stone);
                if ((u + v + 40) % 2 == 0) {
                    plot.put(u, height + 2, v, "stone_brick_wall");
                }
            }
            for (int i = 0; i <= radius + 3; ++i) {
                if (d <= (radius - 0.4) * (1 - i / (radius + 4.0))) {
                    plot.put(u, height + 2 + i, v, "deepslate_tiles");
                }
            }
        }
    }
    plot.put(0, height + radius + 6, 0, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
}

void build_gate(const Groundwork& works, const Plot& plot, Rng rng) {
    World& w = plot.world();
    const Mix cobbles = w.mix({{"cobblestone", 4}, {"stone_bricks", 3}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    const Mix stone = w.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"andesite", 1}, {"mossy_stone_bricks", 1}});
    const Mix asphalt = w.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}}), walk = w.mix({{"smooth_stone", 4}, {"light_gray_concrete", 2}}), grass(w.id("grass_block[snowy=false]"));

    // The cobbled road, with kerbs, lamps and an avenue of trees.
    for (int u = 0; u < kParkStart; ++u) {
        for (int v = -kHalfRoad - 1; v <= kHalfRoad + 1; ++v) {
            for (int h = 1; h <= 5; ++h) {
                plot.put(u, h, v, air);
            }
            plot.put(u, 0, v, std::abs(v) > kHalfRoad ? Mix(w.id("polished_andesite")) : cobbles);
            plot.put(u, -1, v, "cobblestone");
        }
        for (const int v : {-kHalfRoad - 1, kHalfRoad + 1}) {
            if (u > 1 && u < kGateway - 1 && u % 7 == 4) {
                plot.put(u, 1, v, "stone_brick_wall");
                plot.put(u, 2, v, "dark_oak_fence");
                plot.put(u, 3, v, "dark_oak_fence");
                plot.put(u, 4, v, "lantern[hanging=false]");
            }
        }
    }

    // The park: paving, then the turning circle and the lanes to it.
    works.pave(plot, kParkStart, -kHalfPark, kParkEnd, kHalfPark, walk);
    plot.box(kParkStart, 0, -13, kParkEnd - 4, 0, 13, walk);
    plot.box(kCircle, 0, -kHalfRoad, kParkEnd - 2, 0, kHalfRoad, asphalt);
    for (int u = -kCircleOuter; u <= kCircleOuter; ++u) {
        for (int v = -kCircleOuter; v <= kCircleOuter; ++v) {
            const double d = std::hypot(u, v);
            if (d <= kCircleOuter && d > kCircleInner) {
                plot.put(kCircle + u, 0, v, std::abs(d - 10.5) < 0.5 && (u + v + 50) % 4 < 2 ? Mix(w.id("white_concrete")) : asphalt);
            } else if (d <= kCircleInner) {
                plot.put(kCircle + u, 0, v, grass);
                plot.put(kCircle + u, 1, v, d > kCircleInner - 1 ? "stone_brick_slab[type=bottom]" : d > 3.5 ? ((u * 3 + v * 5 + 90) % 4 == 0 ? "red_tulip" : (u + v + 90) % 3 == 0 ? "cornflower" : "short_grass") : "air");
                if (d < 3.3) {
                    plot.put(kCircle + u, 1, v, d > 2.3 ? "stone_bricks" : "water[level=0]");
                }
            }
        }
    }
    plot.box(kCircle, 1, 0, kCircle, 5, 0, "chiseled_stone_bricks");
    plot.put(kCircle, 6, 0, "gold_block");
    plot.put(kCircle, 7, 0, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    for (int u = kCircle + kCircleOuter + 2; u < kParkEnd - 3; u += 5) {
        plot.box(u, 0, 0, u + 2, 0, 0, kMiddleLine);
    }

    // The car park on the right, two double rows with lanes between.
    plot.box(30, 0, 15, kParkEnd - 4, 0, kHalfPark - 2, asphalt);
    plot.box(kCircle - 4, 0, 12, kCircle + 3, 0, 15, asphalt);
    for (const int v : {16, 29}) {
        parking_row(plot.at(31, 0, v), 10, 0.6, rng);
    }
    for (const int u : {31, 51, 71}) {
        lamp_post(plot.at(u, 0, 35), 6, Way::left);
        lamp_post(plot.at(u, 0, 35), 6, Way::right);
    }
    for (int u = 30; u <= kParkEnd - 4; ++u) {
        plot.put(u, 1, kHalfPark - 1, "azalea_leaves[persistent=true]");
        if (u % 9 == 4) {
            plot.put(u, 0, 37, grass);
            grow_tree(w, plot.x(u, 37), plot.y() + 1, plot.z(u, 37), Tree::birch, Rng(rng.bits()));
        }
    }

    // Coaches on the left, nose out, before the visitors' hall.
    plot.box(34, 0, -30, kParkEnd - 4, 0, -14, asphalt);
    for (int i = 0; i <= 6; ++i) {
        plot.box(36 + i * 5, 0, -29, 36 + i * 5, 0, -17, "white_concrete");
        if (i < 6 && rng.chance(0.7)) {
            parked_coach(plot.at(37 + i * 5, 0, -29, Way::right).at(0, 0, -2), i % 2 == 0 ? "red" : car_colour(rng));
        }
    }
    const Plot hall = plot.at(66, 0, -33, Way::back);
    glass_hall(hall, 28, 10, 4, {"smooth_sandstone", "stripped_dark_oak_wood", "polished_andesite", "stone_bricks"});
    furnish_restaurant(hall, 28, 10);
    for (int u = 40; u <= 64; u += 8) {
        bench(plot.at(u, 0, -32, Way::right));
    }

    // The gateway: two round towers, a wall between them with a high arch, and curtain walls to either side.
    const Plot gate = plot.at(kGateway, 0, 0);
    for (int side = -kHalfPark + 6; side <= kHalfPark - 6; ++side) {
        const int a = std::abs(side);
        for (int u = 1; u < kDeep - 1; ++u) {
            const int top = a < 9 ? 12 : 6;
            for (int h = -6; h <= top; ++h) {
                const bool arch = a <= kHalfRoad && h >= 1 && h <= 8 - (a * a) / 6;
                if (!arch && (h > 0 || gate.get(u, h, side) == air)) {
                    gate.put(u, h, side, stone);
                }
            }
            const bool rim = u == 1 || u == kDeep - 2;
            if (rim && side % 2 == 0) {
                gate.put(u, top + 1, side, "stone_bricks");
            } else if (rim) {
                gate.put(u, top + 1, side, "stone_brick_slab[type=bottom]");
            }
        }
        // The end of a raised portcullis, and a string course.
        if (a <= kHalfRoad) {
            const int top = 8 - (a * a) / 6;
            gate.put(2, top, side, "iron_bars");
            gate.put(2, top - 1, side, "iron_bars");
        }
        if (a < 9) {
            gate.put(0, 10, side, gate.facing("stone_brick_stairs", Way::ahead, "half=top"));
            gate.put(kDeep - 1, 10, side, gate.facing("stone_brick_stairs", Way::back, "half=top"));
        }
        if (a > 14 && a % 8 == 0) {
            for (const int u : {0, kDeep - 1}) {
                gate.box(u, 1, side, u, 4, side, stone);
                gate.put(u, 5, side, gate.facing("stone_brick_stairs", u == 0 ? Way::ahead : Way::back, "half=bottom"));
            }
        }
    }
    for (const int side : {-1, 1}) {
        round_tower(gate.at(kDeep / 2, 0, side * 9), 4, 15, stone);
        for (const int face : {-1, kDeep}) {
            gate.put(face, 5, side * 9, gate.facing(face < 0 ? "red_wall_banner" : "blue_wall_banner", face < 0 ? Way::back : Way::ahead));
        }
        gate.put(2, 7, side * 5, "stone_bricks");
        gate.put(kDeep, 4, side * 6, gate.facing("wall_torch", Way::ahead));
        // Posts keep cars off the cobbles.
        for (const int v : {1, 3}) {
            gate.put(kDeep + 3, 1, side * v, "polished_blackstone_wall");
        }
    }
    gate.put(kDeep + 3, 1, 0, "air");
}

}  // namespace

void plan_capital_gate(Groundwork& works) {
    const int rx = works.region_x();
    if (works.region_z() != 0 || std::abs(rx) != 1) {
        return;
    }
    const bool east = rx == 1;
    const CapitalGate gate = works.atlas.capital_gate(east);
    const Plot plot(works.world, east ? region_size : -1, static_cast<int>(gate.height), static_cast<int>(std::floor(gate.z)), east ? Dir::east : Dir::west);
    works.level(plot, kGateway - 1, -kHalfPark, kParkEnd, kHalfPark);
    const std::uint64_t seed = hash_at(stream_seed(works.atlas.seed(), "gate"), rx, 0, 0);
    works.later.push_back([&works, plot, seed] { build_gate(works, plot, Rng(seed)); });
}

void finish_capital_roads(World& world, const Atlas& atlas) {
    const Mix cobbles = world.mix({{"cobblestone", 4}, {"stone_bricks", 3}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    for (const bool east : {true, false}) {
        const CapitalGate gate = atlas.capital_gate(east);
        // The old town's road ends in a half circle some blocks before the edge; start where it still has its full width.
        constexpr int kOverlap = 2;
        const int y = static_cast<int>(gate.height), z = static_cast<int>(std::floor(gate.z));
        const int first = east ? static_cast<int>(gate.x) - kOverlap : 0, last = east ? region_size - 1 : static_cast<int>(gate.x) + kOverlap;
        for (int x = first; x <= last; ++x) {
            for (int v = -kHalfRoad - 1; v <= kHalfRoad + 1; ++v) {
                for (int k = 1; k <= 5; ++k) {
                    world.set(x, y + k, z + v, air);
                }
                world.set(x, y, z + v, std::abs(v) > kHalfRoad ? world.id("polished_andesite") : cobbles.at(x, y, z + v));
                for (int k = 1; k <= 8 && (k == 1 || world.get(x, y - k, z + v) == air); ++k) {
                    world.set(x, y - k, z + v, world.id("cobblestone"));
                }
            }
        }
    }
}
