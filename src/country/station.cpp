// The railway's stations, one at each city's edge where the second street comes out.
#include <array>
#include <cmath>

#include "country/site.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kForecourt = 16;      // blocks between the city's edge and the buffers
constexpr int kPlatformEnd = 80;
constexpr int kNear = 6, kFar = 10; // a platform covers these columns each side of the middle
constexpr int kHallEnd = 26;        // the far wall of the station hall

// The plot starts at the city's edge and looks along the rails; v = 0 is between the tracks.
void build_station(const Site& site, const Plot& plot, Rng rng) {
    World& w = plot.world();
    const Mix paving = w.mix({{"smooth_stone", 4}, {"light_gray_concrete", 2}, {"andesite", 1}}), asphalt = w.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}});
    const Mix brick = w.mix({{"bricks", 6}, {"granite", 1}}), platform = w.mix({{"polished_andesite", 3}, {"smooth_stone", 2}});
    site.pave(plot, 0, -kHallEnd - 2, kForecourt - 1, kHallEnd + 2, paving);
    // The street runs on into a small loop where taxis wait.
    plot.box(0, 0, -3, 6, 0, 3, asphalt);
    plot.box(4, 0, -20, 9, 0, 20, asphalt);
    for (int v = -18; v <= 14; v += 8) {
        plot.put(9, 0, v, "white_concrete");
        if (rng.chance(0.5)) {
            parked_car(plot.at(6, 0, v + 1, Way::right), v % 16 == 0 ? "yellow" : car_colour(rng));
        }
    }
    for (const int v : {-22, 22}) {
        plot.put(4, 0, v, "grass_block[snowy=false]");
        grow_tree(w, plot.x(4, v), plot.y() + 1, plot.z(4, v), Tree::birch, Rng(rng.bits()));
        lamp_post(plot.at(10, 0, v), 6, Way::back);
    }

    // Buffers at the end of each track.
    for (const int track : {-2, 2}) {
        plot.box(kForecourt - 1, 1, track - 1, kForecourt - 1, 2, track + 1, "red_concrete");
        plot.put(kForecourt - 1, 2, track, "white_concrete");
        plot.box(kForecourt - 2, 1, track, kForecourt - 2, 1, track, "polished_deepslate");
    }
    plot.box(kForecourt - 3, 1, -5, kForecourt - 3, 1, 5, "stone_brick_wall");

    // Platforms, one block up, with a roof along most of their length.
    for (const int side : {-1, 1}) {
        for (int u = kForecourt - 3; u <= kPlatformEnd; ++u) {
            for (int a = kNear; a <= kFar; ++a) {
                const int v = side * a;
                plot.put(u, 0, v, "stone_bricks");
                plot.put(u, 1, v, a == kNear ? Mix(w.id("smooth_quartz")) : a == kNear + 1 ? Mix(w.id("yellow_concrete")) : platform);
                for (int h = 2; h <= 6; ++h) {
                    plot.put(u, h, v, air);
                }
                const bool roofed = u >= kForecourt && u <= 62;
                if (roofed) {
                    const bool post = a == kFar - 1 && u % 8 == 0;
                    if (post) {
                        plot.box(u, 2, v, u, 5, v, "dark_oak_fence");
                        for (const int way : {-1, 1}) {
                            plot.put(u + way, 5, v, plot.facing("dark_oak_stairs", way > 0 ? Way::back : Way::ahead, "half=top"));
                        }
                    }
                    plot.put(u, 6, v, a == kNear || u == kForecourt || u == 62 ? "dark_oak_planks" : "deepslate_tiles");
                    if (a == kFar - 2 && u % 8 == 4) {
                        plot.put(u, 5, v, "lantern[hanging=true]");
                    }
                    if (a == kNear) {
                        plot.put(u, 5, v, "dark_oak_trapdoor[facing=north,half=top,open=false,powered=false,waterlogged=false]");
                    }
                } else if (a == kFar && u % 3 != 0) {
                    plot.put(u, 2, v, "iron_bars");
                }
            }
            if (u % 12 == 2 && u > kForecourt) {
                bench(plot.at(u, 1, side * (kFar - 1) + (side > 0 ? 0 : 0), side > 0 ? Way::left : Way::right));
            }
        }
        // A gentle way up from the forecourt.
        for (int a = kNear; a <= kFar; ++a) {
            plot.put(kForecourt - 4, 1, side * a, plot.facing("stone_brick_stairs", Way::ahead, "half=bottom"));
        }
        // The far end slopes back to the ballast.
        for (int a = kNear; a <= kFar; ++a) {
            plot.put(kPlatformEnd + 1, 1, side * a, plot.facing("stone_brick_stairs", Way::back, "half=bottom"));
        }
    }
    // A covered footbridge joins the platforms beyond the roofs.
    constexpr int kBridge = 72, kHigh = 10;
    for (const int side : {-1, 1}) {
        for (int i = 0; i < kHigh - 1; ++i) {
            const int u = kBridge - kHigh + 1 + i + 1;
            for (const int a : {kNear + 2, kNear + 3}) {
                plot.box(u, 2, side * a, u, 1 + i, side * a, "bricks");
                plot.put(u, 2 + i, side * a, plot.facing("stone_brick_stairs", Way::ahead, "half=bottom"));
            }
            plot.put(u, 3 + i, side * (kNear + 1), "iron_bars");
            plot.put(u, 3 + i, side * kFar, "iron_bars");
            plot.box(u, 2, side * kFar, u, 2 + i, side * kFar, brick);
            plot.box(u, 2 + i, side * (kNear + 1), u, 2 + i, side * (kNear + 1), "stone_bricks");
        }
        plot.box(kBridge + 1, 2, side > 0 ? kNear + 1 : -kFar, kBridge + 3, kHigh, side > 0 ? kFar : -kNear - 1, brick);
    }
    for (int v = -kFar; v <= kFar; ++v) {
        for (int u = kBridge + 1; u <= kBridge + 3; ++u) {
            plot.put(u, kHigh, v, "stone_bricks");
            const bool edge = u == kBridge + 3 || std::abs(v) == kFar || (u == kBridge + 1 && (std::abs(v) < kNear + 2 || std::abs(v) > kNear + 3));
            for (int h = kHigh + 1; h <= kHigh + 3; ++h) {
                plot.put(u, h, v, !edge ? "air" : h == kHigh + 1 ? "bricks" : v % 4 == 0 ? "dark_oak_log[axis=y]" : "glass");
            }
            plot.put(u, kHigh + 4, v, "deepslate_tiles");
        }
    }

    // The hall stands on the right, with a clock over its door.
    const Plot hall = plot.at(kForecourt - 2, 0, kFar + 1);
    constexpr int kLong = 26, kDeep = kHallEnd - kFar - 1, kWall = 7;
    for (int v = 0; v <= kDeep; ++v) {
        for (int u = 0; u <= kLong; ++u) {
            const bool ends = u == 0 || u == kLong, sides = v == 0 || v == kDeep;
            const bool pier = (ends && v % 5 == 0) || (sides && u % 5 == 0) || (ends && sides);
            hall.put(u, 0, v, (u + v) % 2 == 0 ? "polished_diorite" : "polished_andesite");
            for (int h = 1; h <= kWall; ++h) {
                const bool window = (ends || sides) && !pier && h >= 3 && h <= 5 && (ends ? v % 5 != 0 : u % 5 != 0);
                if (window) {
                    hall.put(u, h, v, "glass_pane");
                } else if (ends || sides) {
                    hall.put(u, h, v, h == 1 || h == kWall || pier ? Mix(w.id(pier && h < kWall ? "bricks" : "smooth_sandstone")) : brick);
                } else {
                    hall.put(u, h, v, air);
                }
            }
        }
    }
    // A steep slate roof along the rails.
    for (int i = -1; i <= kDeep / 2 + 1; ++i) {
        for (int u = -1; u <= kLong + 1; ++u) {
            const int h = kWall + 1 + i;
            if (i > kDeep / 2) {
                continue;
            }
            hall.put(u, h, i, hall.facing("deepslate_tile_stairs", Way::right, "half=bottom"));
            hall.put(u, h, kDeep - i, hall.facing("deepslate_tile_stairs", Way::left, "half=bottom"));
            if (u == 0 || u == kLong) {
                for (int v = i + 1; v < kDeep - i; ++v) {
                    hall.put(u, h, v, v == kDeep / 2 && i == 1 ? Mix(w.id("sea_lantern")) : brick);
                }
            }
        }
    }
    for (int u = -1; u <= kLong + 1; ++u) {
        hall.put(u, kWall + 2 + kDeep / 2, kDeep / 2, "deepslate_tile_slab[type=bottom]");
        if (kDeep % 2 != 0) {
            hall.put(u, kWall + 2 + kDeep / 2, kDeep / 2 + 1, "deepslate_tile_slab[type=bottom]");
        }
    }
    // Doors to the forecourt and to the platform.
    for (int v = kDeep / 2 - 1; v <= kDeep / 2 + 1; ++v) {
        for (int h = 1; h <= 3; ++h) {
            hall.put(0, h, v, "air");
        }
    }
    for (const int u : {12, 13}) {
        for (int h = 2; h <= 4; ++h) {
            hall.put(u, h, 0, "air");
        }
        hall.put(u, 1, 0, "stone_bricks");
        hall.put(u, 1, 1, hall.facing("stone_brick_stairs", Way::left, "half=bottom"));
    }
    // Ticket windows, benches and lights.
    for (int u = 18; u <= kLong - 1; ++u) {
        hall.put(u, 1, kDeep / 2, u == 21 ? "dark_oak_planks" : "dark_oak_planks");
        hall.put(u, 2, kDeep / 2, "iron_bars");
        hall.put(u, 3, kDeep / 2, "dark_oak_slab[type=bottom]");
    }
    hall.put(18, 1, kDeep / 2, "air");
    hall.put(18, 2, kDeep / 2, "air");
    for (const int u : {4, 8, 15}) {
        bench(hall.at(u, 0, kDeep - 4, Way::left).at(0, 0, 0));
        hall.put(u, kWall - 1, kDeep / 2, "lantern[hanging=true]");
        hall.put(u, kWall, kDeep / 2, hall.axis("dark_oak_log", Way::right));
    }
    // The clock.
    for (int v = kDeep / 2 - 1; v <= kDeep / 2 + 1; ++v) {
        for (int h = kWall - 1; h <= kWall + 1; ++h) {
            hall.put(-1, h, v, v == kDeep / 2 || h == kWall ? "smooth_quartz" : "polished_deepslate");
        }
    }
    hall.put(-1, kWall, kDeep / 2, "black_concrete");
}

// Four blue and white coaches, waiting to leave.
void build_train(const Plot& plot) {
    constexpr int kCoaches = 3, kCoach = 15;
    for (int c = 0; c < kCoaches; ++c) {
        const Plot coach = plot.at(c * (kCoach + 1), 0, 0);
        const bool front = c == kCoaches - 1;
        for (int u = 0; u < kCoach; ++u) {
            for (int v = -1; v <= 1; ++v) {
                const bool wall = v != 0 || u == 0 || u == kCoach - 1;
                const bool nose = front && u == kCoach - 1;
                const bool door = v != 0 && (u == 4 || u == 10);
                coach.put(u, 2, v, u % 7 == 2 ? "black_concrete" : "gray_concrete");
                coach.put(u, 3, v, wall ? (nose ? "yellow_concrete" : door ? "light_gray_concrete" : "blue_concrete") : "air");
                coach.put(u, 4, v, wall ? (door ? "light_gray_stained_glass" : u % 3 == 0 && !nose ? "white_concrete" : "black_stained_glass") : "air");
                coach.put(u, 5, v, nose && v == 0 ? "sea_lantern" : "white_concrete");
            }
            if (u % 3 == 1 && u > 1 && u < kCoach - 1) {
                coach.put(u, 3, 0, coach.facing("warped_stairs", Way::back, "half=bottom"));
            }
        }
        if (!front) {
            coach.put(kCoach, 2, 0, "black_concrete");
            coach.put(kCoach, 3, 0, "black_wool");
        }
    }
}

}  // namespace

void plan_stations(Site& site) {
    for (const auto& road : site.roads.roads) {
        if (road->kind != RoadKind::rail) {
            continue;
        }
        const RoadPoint& a = road->points.front();
        const RoadPoint& b = road->points.back();
        if (!site.inside(static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.z)))) {
            continue;
        }
        const bool east = std::abs(a.along_x) > 0.5;
        const std::uint64_t seed = stream_seed(site.atlas.seed(), "stations");
        const Plot from(site.world, static_cast<int>(std::floor(a.x)) - (east ? kForecourt : 0), static_cast<int>(a.height), static_cast<int>(std::floor(a.z)) - (east ? 0 : kForecourt), east ? Dir::east : Dir::south);
        const Plot to(site.world, static_cast<int>(std::floor(b.x)) + (east ? kForecourt - 1 : 0), static_cast<int>(b.height), static_cast<int>(std::floor(b.z)) + (east ? 0 : kForecourt - 1), east ? Dir::west : Dir::north);
        for (const Plot& plot : {from, to}) {
            site.level(plot, 0, -kHallEnd - 2, kForecourt - 1, kHallEnd + 2);
            site.level(plot, kForecourt, -kFar - 1, kPlatformEnd + 1, kFar + 1);
            site.level(plot, kForecourt, kFar, kForecourt + 26, kHallEnd + 2);
            Rng rng(hash_at(seed, plot.x(0, 0), 0, plot.z(0, 0)));
            site.later.push_back([&site, plot, rng]() mutable {
                build_station(site, plot, Rng(rng.bits()));
                if (rng.chance(0.6)) {
                    build_train(plot.at(18, 0, rng.chance(0.5) ? 2 : -2));
                }
            });
        }
    }
}
