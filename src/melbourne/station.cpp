// Flinders Street Station: the ochre front along Flinders Street with its clock tower, the dome over the corner with the
// clocks under it, and behind them the concourse above the platforms by the river. The railway runs west in a cutting.
#include <algorithm>
#include <array>
#include <cmath>

#include "melbourne/town.hpp"
#include "metro/rooms.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

constexpr Block kFront{216, 367, 288, 380};
constexpr int kBay = 6, kCornice = 15;
constexpr int kBallast = -4;      // top of the ballast; platforms are one higher than the rails' bed
constexpr int kDeckWest = 266;    // the concourse lies over the tracks from here to the street
constexpr int kLineWest = 97, kLineEast = 372;
constexpr std::array kRails{386, 389, 396};
constexpr int kRailNorth = 381, kRailSouth = 398;

struct Paint {
    Mix wall, trim, base;
    std::string dome = "waxed_oxidized_copper", dome_stairs = "waxed_oxidized_cut_copper";
};

Paint paint_of(const Town& t) {
    return {t.world().mix({{"yellow_terracotta", 6}, {"honeycomb_block", 1}}), t.cream, t.world().mix({{"bricks", 4}, {"granite", 1}})};
}

// The railway's cutting from Spencer Street, under the station and the square, into the tunnel beyond.
void railway(const Town& t) {
    const Mix wall = t.world().mix({{"deepslate_bricks", 4}, {"bricks", 1}, {"polished_deepslate", 1}}), ballast = t.world().mix({{"andesite", 3}, {"cobblestone", 1}, {"stone", 2}});
    const Mix edge(t.id("yellow_concrete")), paving = t.world().mix({{"smooth_stone", 4}, {"polished_andesite", 1}});
    for (int x = kLineWest; x <= kLineEast; ++x) {
        const bool station = x >= 207 && x <= 287;
        // Streets and squares pass over it.
        const bool covered = x > kFront.x1 || std::abs(x - 128) <= 6;
        t.box(x, kBallast - 1, kRailNorth - 1, x, covered ? -1 : 0, kRailNorth - 1, wall);
        t.box(x, kBallast - 1, kRailSouth, x, covered ? -1 : 1, kRailSouth, wall);
        if (!covered) {
            t.clear(x, kBallast + 1, kRailNorth, x, 0, kRailSouth - 1);
            t.set(x, 2, kRailSouth, slab("polished_deepslate"));
        } else {
            t.clear(x, kBallast + 1, kRailNorth, x, -2, kRailSouth - 1);
            t.box(x, -1, kRailNorth, x, -1, kRailSouth - 1, "smooth_stone");
        }
        t.box(x, kBallast, kRailNorth, x, kBallast, kRailSouth - 1, ballast);
        for (const int z : kRails) {
            t.set(x, kBallast + 1, z, "rail[shape=east_west,waterlogged=false]");
            if (!covered && x < kDeckWest) {
                t.set(x, 1, z, "iron_chain[axis=x]");  // the wire
            }
        }
        if (!covered && !station && x % 18 == 0) {
            for (const int z : {kRailNorth, kRailSouth - 1}) {
                t.box(x, kBallast + 1, z, x, 3, z, "iron_bars");
            }
            t.box(x, 3, kRailNorth, x, 3, kRailSouth - 1, "iron_chain[axis=z]");
            for (const int z : kRails) {
                t.set(x, 2, z, "iron_chain[axis=y]");
            }
        }
        if (covered && x % 8 == 0) {
            t.set(x, -1, 392, "sea_lantern");
        }
        if (!station) {
            continue;
        }
        for (const auto& [z0, z1] : {std::pair{381, 384}, std::pair{391, 394}}) {
            t.box(x, kBallast + 1, z0, x, kBallast + 1, z1, paving);
            t.set(x, kBallast + 1, z1, edge);
            if (z0 > 385) {
                t.set(x, kBallast + 1, z0, edge);
            }
        }
    }
    for (const int x : {kLineWest - 1, kLineEast + 1}) {
        t.box(x, kBallast, kRailNorth, x, -1, kRailSouth - 1, "black_concrete");
    }
}

void platforms(const Town& t) {
    // Sawtooth canopies on iron columns, benches, and boards that say where the trains go.
    for (const auto& [z0, z1, middle] : {std::tuple{381, 385, 382}, std::tuple{390, 395, 393}}) {
        for (int x = 208; x < kDeckWest; ++x) {
            for (int z = z0; z <= z1; ++z) {
                const bool edge = z == z1 || (z == z0 && z0 > 385);
                t.set(x, 2, z, edge ? slab("waxed_oxidized_cut_copper") : x % 6 == 2 ? "glass" : "light_gray_concrete");
            }
            if (x % 6 == 0) {
                t.box(x, -2, middle, x, 1, middle, "dark_oak_fence");
                t.set(x, 1, middle + 1, "lantern[hanging=true]");
            } else if (x % 12 == 3) {
                t.set(x, -2, middle, stair("dark_oak", Dir::north));
                t.set(x + 1, -2, middle, stair("dark_oak", Dir::north));
            } else if (x % 24 == 8) {
                t.box(x, 0, middle, x + 1, 0, middle, "blue_concrete");
                t.box(x, 1, middle, x + 1, 1, middle, "iron_chain[axis=y]");
            } else if (x % 24 == 20) {
                t.set(x, -2, middle, "green_concrete");
            }
        }
        t.spot("station platform", 230, kBallast + 1, middle + (z0 < 385 ? 1 : -1));
    }
}

// The floor over the tracks, open to the main hall on the north side, with barriers and stairs to each platform.
void concourse(const Town& t, const Paint& p) {
    const int x0 = kDeckWest, x1 = 288, z0 = 381, z1 = kRailSouth;
    t.box(x0, -1, z0, x1, -1, z1, "smooth_stone");
    t.clear(x0, 0, z0, x1, 7, z1);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            t.set(x, 0, z, (x + z) % 6 == 0 || (x - z + 600) % 6 == 0 ? "polished_andesite" : "polished_diorite");
            const bool glass = x % 4 != 0 && z % 5 != 0;
            t.set(x, 7, z, glass ? "glass" : "light_gray_concrete");
            if (!glass && x % 4 == 0 && z % 5 == 0) {
                t.set(x, 6, z, "sea_lantern");
            }
        }
    }
    // Long arched openings towards the street and the river.
    const auto wall = [&](int x, int z, int at, Dir in) {
        const bool pier = at % 5 == 0;
        t.box(x, 1, z, x, 7, z, pier ? p.trim : p.wall);
        if (!pier) {
            t.box(x, 1, z, x, 1, z, p.base);
            t.box(x, 2, z, x, 5, z, at % 5 == 1 || at % 5 == 4 ? "glass_pane" : "glass_pane");
        }
        t.set(x + dx(opposite(in)), 7, z + dz(opposite(in)), stair("smooth_sandstone", in, true));
        t.set(x, 8, z, pier ? "smooth_sandstone" : "sandstone_wall");
    };
    for (int x = x0; x <= x1; ++x) {
        wall(x, z1, x - x0, Dir::north);
    }
    for (int z = z0 + 1; z < z1; ++z) {
        wall(x1, z, z - z0, Dir::west);
    }
    // The way in from St Kilda Road, under a small canopy.
    t.clear(x1, 1, 388, x1, 4, 391);
    t.box(x1, 5, 387, x1, 5, 392, "blue_concrete");
    // Ticket barriers across the hall; the gaps between them stand open.
    for (int z = z0; z < z1; ++z) {
        const bool gap = z % 3 == 1;
        if (!gap) {
            t.set(274, 1, z, z % 3 == 0 ? "light_gray_concrete" : "lime_stained_glass");
        } else {
            t.set(274, 4, z, "lime_concrete");
        }
        t.set(274, 5, z, "black_concrete");
    }
    // Boards with the departures, in the blue of the railways.
    t.box(278, 4, 384, 278, 5, 395, "blue_concrete");
    t.box(279, 5, 384, 279, 5, 395, "white_concrete");
    // West edge: a rail, with a stair of three steps down to each platform.
    t.box(x0, 1, z0, x0, 1, z1 - 1, "iron_bars");
    for (const auto& [a, b] : {std::pair{382, 383}, std::pair{392, 393}}) {
        for (int z = a; z <= b; ++z) {
            t.set(x0, 1, z, air);
            for (int step = 0; step < 3; ++step) {
                const int x = x0 - 1 - step;
                t.clear(x, -2, z, x, 2, z);
                t.box(x, -2, z, x, -1 - step, z, "smooth_stone");
                t.set(x, 0 - step, z, air);
                t.set(x, -step, z, stair("polished_andesite", Dir::east));
            }
        }
    }
    for (int x = x0 - 4; x < x0; ++x) {
        t.clear(x, 2, 381, x, 2, 385);
        t.clear(x, 2, 390, x, 2, 395);
    }
    for (const int z : {386, 397}) {
        t.set(282, 1, z, stair("dark_oak", z < 390 ? Dir::north : Dir::south));
        t.set(283, 1, z, stair("dark_oak", z < 390 ? Dir::north : Dir::south));
    }
    t.box(280, 1, 382, 284, 2, 382, "white_concrete");  // the ticket machines
    for (int x = 280; x <= 284; x += 2) {
        t.set(x, 2, 383, "stone_button[face=wall,facing=south,powered=false]");
    }
    t.spot("station concourse", 280, 0, 390);
}

// Shops at the street, offices above, and the ballroom at the top.
void inside(const Kit& k) {
    const int back = k.depth() - 2;
    const std::vector<int> rises{5, 5};
    constexpr int kStair = 38;
    for (const int h : {0, 5, 10}) {
        k.box(16, h, 2, k.width() - 2, h, back, h == 0 ? "polished_andesite" : h == 10 ? "spruce_planks" : "oak_planks");
        for (int u = 18; u < k.width() - 2; u += 5) {
            for (const int v : {4, 10}) {
                k.put(u, h == 0 ? 5 : h == 5 ? 10 : 14, v, "sea_lantern");
            }
        }
    }
    k.stairwell(kStair, 0, 8, rises, k.id("smooth_sandstone"), "polished_andesite", false);
    k.door(kStair + 2, 1, 8, Side::back, "dark_oak");
    k.door(kStair + 2, 6, 8, Side::back, "dark_oak");
    k.door(kStair + 2, 11, 8, Side::back, "dark_oak");
    // Shops: two bays each, open to the street.
    static constexpr std::array kTrades{RoomKind::bakery, RoomKind::cafe, RoomKind::books, RoomKind::grocer};
    int n = 0;
    for (int u = 19; u + 8 < k.width() - 3; u += 9) {
        const int u1 = u + 8;
        if (u1 >= kStair - 1 && u <= kStair + 9) {
            // The way through to the offices.
            continue;
        }
        k.box(u - 1, 1, 2, u - 1, 4, back, "smooth_sandstone");
        k.box(u1, 1, 2, u1, 4, back, "smooth_sandstone");
        k.box(u, 1, 9, u1 - 1, 4, 9, "white_terracotta");
        const int door = 3;
        metro::fit_room(k.part(u, 2, u1 - 1, 8), kTrades[static_cast<std::size_t>(n++) % kTrades.size()], door, static_cast<std::uint64_t>(u));
        k.spot("station shop", u + door, 0, 3);
    }
    // First floor: offices on both sides of the stairs.
    for (const auto& [a, b] : {std::pair{17, 36}, std::pair{49, k.width() - 3}}) {
        metro::fit_room(k.part(a, 2, b, back).raised(5), RoomKind::desks, (b - a) / 2, 7);
    }
    k.spot("station offices", kStair + 2, 5, 6);
    // The ballroom: an empty floor under chandeliers, with a stage.
    for (int u = 22; u < k.width() - 3; u += 8) {
        k.put(u, 14, 6, "sea_lantern");
        k.put(u, 13, 6, "lantern[hanging=true]");
    }
    k.box(k.width() - 9, 11, 3, k.width() - 3, 11, back - 1, "dark_oak_planks");
    k.box(k.width() - 2, 12, 3, k.width() - 2, 14, back - 1, "red_wool");
    k.spot("station ballroom", 28, 10, 6);
}

void long_front(const Kit& k, const Paint& p) {
    const int w = k.width(), d = k.depth();
    k.box(15, 1, 1, w - 1, kCornice, d - 1, air);
    for (const bool front : {true, false}) {
        const int v = front ? 1 : d - 1, out = front ? 0 : d, in = front ? 2 : d - 2;
        const Side outward = front ? Side::front : Side::back;
        for (int u = 15; u < w; ++u) {
            const int at = u % kBay;
            const bool pier = at == 0 || u == w - 1;
            k.box(u, 1, v, u, kCornice, v, pier ? p.trim : p.wall);
            k.box(u, 1, v, u, 1, v, p.base);
            if (pier) {
                if (front) {
                    k.box(u, 1, out, u, kCornice - 1, out, p.trim);
                    k.put(u, 1, out, p.base);
                }
            } else {
                // Ground floor: wide shop windows. Above: two storeys of round-headed windows, set back.
                k.box(u, front ? 1 : 2, v, u, 3, v, "glass_pane");
                k.put(u, 4, v, p.trim);
                if (at >= 2 && at <= 4) {
                    for (const int h : {6, 11}) {
                        const int top = h + 2;
                        k.box(u, h + 1, v, u, top + (at == 3 ? 1 : 0), v, air);
                        k.box(u, h + 1, in, u, top + 1, in, "light_blue_stained_glass");
                        if (at != 3) {
                            k.put(u, top + 1, v, k.stairs("smooth_sandstone", at == 2 ? Side::left : Side::right, true));
                        }
                        k.put(u, h, v, p.trim);
                        k.put(u, h, v + dv(outward), k.stairs("smooth_sandstone", across(outward), true));
                    }
                } else {
                    k.put(u, 8, v, p.trim);
                    k.put(u, 13, v, p.trim);
                }
            }
            k.put(u, 5, v, p.trim);
            k.put(u, 10, v, p.trim);
            k.put(u, kCornice, v, p.trim);
            k.put(u, kCornice, out, k.stairs("smooth_sandstone", across(outward), true));
            if (front) {
                k.put(u, kCornice, -1, pier ? k.stairs("smooth_sandstone", Side::back, true) : "air");
            }
            k.put(u, kCornice + 1, v, pier ? "smooth_sandstone" : "sandstone_wall");
            if (pier) {
                k.put(u, kCornice + 2, v, "waxed_oxidized_cut_copper_slab[type=bottom]");
            }
        }
    }
    // The west end.
    for (int v = 1; v < d; ++v) {
        k.box(w - 1, 1, v, w - 1, kCornice, v, v % 4 == 1 ? p.trim : p.wall);
        k.put(w - 1, 1, v, p.base);
        if (v % 4 == 3) {
            for (const int h : {2, 7, 12}) {
                k.box(w - 1, h, v, w - 1, h + 1, v, "light_blue_stained_glass");
            }
        }
        k.put(w - 1, kCornice, v, p.trim);
    }
    k.box(15, 1, 1, 15, kCornice, d - 1, p.wall);
    // A low roof of brown sheets behind the parapet.
    for (int v = 2; v < d - 1; ++v) {
        const int up = std::min(v - 2, d - 2 - v);
        for (int u = 16; u < w - 1; ++u) {
            k.put(u, kCornice, v, "smooth_sandstone");
            k.box(u, kCornice + 1, v, u, kCornice + 1 + up / 2, v, "red_terracotta");
            k.put(u, kCornice + 1 + (up + 1) / 2, v, up % 2 == 1 ? "red_terracotta" : "granite_slab[type=bottom]");
        }
    }
    // The verandah over the footpath.
    for (int u = 16; u < w - 1; ++u) {
        for (int v = -2; v <= 0; ++v) {
            if (k.empty(u, 5, v) || v < 0) {
                k.put(u, 5, v, v == -2 ? "red_concrete_slab[type=top]" : "waxed_oxidized_cut_copper_slab[type=top]");
            }
        }
        if (u % kBay == 3) {
            k.put(u, 4, -1, "lantern[hanging=true]");
        }
    }
}

// Under the great arch of the middle bay, and above the west end, the roof breaks forward.
void arched_gable(const Kit& k, const Paint& p, int middle) {
    constexpr int kHalf = 6;
    for (int u = -kHalf; u <= kHalf; ++u) {
        for (int h = 6; h <= 22; ++h) {
            const double away = std::hypot(u, std::max(0, h - 14));
            if (h >= 14 && away > kHalf + 0.4) {
                continue;
            }
            const bool frame = away > kHalf - 1.5 || (h < 14 && std::abs(u) >= kHalf - 1) || h == 6;
            k.put(middle + u, h, 0, frame ? p.trim : u % 3 == 0 || h == 14 ? p.wall : Mix(k.id("light_blue_stained_glass")));
            if (h > kCornice) {
                k.box(middle + u, h, 1, middle + u, h, 5, frame ? p.trim : Mix(air));
                k.put(middle + u, h, 5, away > kHalf - 1.5 ? p.trim : p.wall);
                if (away > kHalf - 0.6) {
                    k.box(middle + u, h, -1, middle + u, h, -1, p.trim);
                }
            }
        }
    }
}

void clock(const Kit& k, int u, int h, int v, bool along_u) {
    // A white face of three by three with black hands and a dark rim.
    for (int a = -2; a <= 2; ++a) {
        for (int b = -2; b <= 2; ++b) {
            if (std::abs(a) + std::abs(b) == 4) {
                continue;
            }
            const bool rim = std::abs(a) == 2 || std::abs(b) == 2;
            const bool hand = (a == 0 && b >= 0 && b < 2) || (a == 1 && b == 0);
            k.put(u + (along_u ? a : 0), h + b, v + (along_u ? 0 : a), rim ? "smooth_sandstone" : hand ? "black_concrete" : "white_concrete");
        }
    }
}

void clock_tower(const Kit& k, const Paint& p) {
    const int c = k.width() - 11, m = 5;  // its middle
    constexpr int kHalf = 4, kTop = 30;
    for (int h = kCornice + 1; h <= kTop; ++h) {
        const int half = h < 24 ? kHalf : kHalf - 0;
        for (int u = -half; u <= half; ++u) {
            for (int v = -half; v <= half; ++v) {
                const bool edge = std::abs(u) == half || std::abs(v) == half, corner = std::abs(u) >= half - 1 && std::abs(v) >= half - 1;
                k.put(c + u, h, m + v, !edge ? Mix(h == kTop ? k.id("smooth_sandstone") : air) : corner || h == 18 || h == kTop ? p.trim : p.wall);
            }
        }
    }
    for (int v = 0; v <= 1; ++v) {
        clock(k, c, 26, m + (v == 0 ? -kHalf : kHalf), true);
        clock(k, c + (v == 0 ? -kHalf : kHalf), 26, m, false);
    }
    for (int i = -1; i <= 1; ++i) {
        k.box(c + i, 20, m - kHalf, c + i, 22, m - kHalf, "light_blue_stained_glass");
        k.box(c + i, 20, m + kHalf, c + i, 22, m + kHalf, "light_blue_stained_glass");
    }
    for (int u = -kHalf - 1; u <= kHalf + 1; ++u) {
        for (int v = -kHalf - 1; v <= kHalf + 1; ++v) {
            if (std::max(std::abs(u), std::abs(v)) == kHalf + 1) {
                const Side in = std::abs(v) == kHalf + 1 ? (v < 0 ? Side::back : Side::front) : u < 0 ? Side::right : Side::left;
                k.put(c + u, kTop, m + v, k.stairs("smooth_sandstone", in, true));
            }
        }
    }
    // A bell-shaped copper roof.
    static constexpr std::array kBell{4.4, 4.0, 3.4, 2.6, 2.0, 1.6, 1.5, 0.8, 0.5};
    for (std::size_t n = 0; n < kBell.size(); ++n) {
        for (int u = -5; u <= 5; ++u) {
            for (int v = -5; v <= 5; ++v) {
                if (std::hypot(u, v) <= kBell[n]) {
                    k.put(c + u, kTop + 1 + static_cast<int>(n), m + v, p.dome);
                }
            }
        }
    }
    k.box(c, kTop + 10, m, c, kTop + 13, m, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
}

// The corner everyone meets at: a round front with the clocks over the steps, a fan window, and the dome.
void corner(const Kit& k, const Paint& p) {
    constexpr double kC = 7, kR = 7.45;
    constexpr int kTop = 17;
    k.clear(-2, 1, -2, 14, kTop + 2, 13);
    for (int v = -1; v <= 15; ++v) {
        for (int u = -1; u <= 15; ++u) {
            const double x = u - kC, z = v - kC, r = std::hypot(x, z);
            if (r > kR + 1.1) {
                continue;
            }
            // 0 where it looks out over the crossing.
            const double angle = std::atan2(x - z, -(x + z)), off = std::abs(angle) * kR;
            const bool wall = r > kR - 1.15 && r <= kR, ledge = r > kR;
            const bool outer = angle > -2.2 && angle < 2.2;
            for (int h = 0; h <= kTop; ++h) {
                if (ledge) {
                    if (outer && (h == 6 || h == kTop)) {
                        k.put(u, h, v, p.trim);
                    }
                    continue;
                }
                if (h == 0) {
                    k.put(u, 0, v, r < 2 ? "yellow_terracotta" : r < 3 ? "polished_deepslate" : (u + v) % 2 == 0 ? "polished_diorite" : "polished_andesite");
                    continue;
                }
                if (!wall) {
                    k.put(u, h, v, h == kTop ? "smooth_sandstone" : "air");
                    continue;
                }
                Mix what = p.wall;
                if (!outer) {
                    what = h <= 5 ? Mix(air) : p.wall;  // open to the halls behind
                } else if (h <= 5) {
                    const bool column = std::abs(std::fmod(off + 0.9, 3.4)) < 1.0;
                    what = off < 7.6 ? (column && off > 1.2 ? p.trim : Mix(air)) : h == 1 ? p.base : p.wall;
                    if (h == 5 && off < 7.6) {
                        what = p.trim;
                    }
                } else if (h == 7 && off < 7.6) {
                    what = Mix(k.id((u + v) % 2 == 0 ? "white_concrete" : "black_concrete"));  // the clocks
                } else if (h == 6 || h == 8) {
                    what = p.trim;
                } else if (h >= 9 && h < kTop) {
                    const double fan = std::hypot(off, (h - 9) * 0.95);
                    if (fan < 5.2) {
                        const double spoke = std::fmod(std::atan2(h - 9 + 0.01, angle * kR) + 0.26, 0.52);
                        what = fan > 2.2 && spoke < 0.1 ? p.trim : fan < 1.2 ? p.trim : Mix(k.id("orange_stained_glass"));
                    } else if (fan < 6.4) {
                        what = p.trim;
                    }
                }
                k.put(u, h, v, what);
            }
        }
    }
    // Drum, dome and lantern.
    for (int v = -1; v <= 15; ++v) {
        for (int u = -1; u <= 15; ++u) {
            const double r = std::hypot(u - kC, v - kC), angle = std::atan2(v - kC, u - kC);
            for (int h = kTop + 1; h <= 40; ++h) {
                const int up = h - kTop;
                double outside = 0;
                Mix what = p.wall;
                if (up <= 5) {
                    outside = 6.4;
                    const double pilaster = std::fmod(angle + 6.2832 + 0.13, 6.2832 / 12);
                    what = up == 1 || up == 5 || pilaster < 0.26 ? p.trim : up >= 2 && up <= 4 ? Mix(k.id("light_blue_stained_glass")) : p.wall;
                    if (up == 5) {
                        outside = 7.2;
                    }
                } else if (up <= 14) {
                    outside = 6.7 * std::sqrt(std::max(0.0, 1 - (up - 5.6) * (up - 5.6) / 84.0));
                    const double rib = std::fmod(angle + 6.2832 + 0.09, 6.2832 / 8);
                    what = Mix(k.id(rib < 0.18 && r > 2.5 ? "waxed_weathered_copper" : "waxed_oxidized_copper"));
                } else if (up <= 18) {
                    outside = 1.8;
                    what = up == 15 || up == 18 ? p.trim : (std::abs(u - 7) == 1) == (std::abs(v - 7) == 1) ? p.trim : Mix(k.id("light_blue_stained_glass"));
                } else if (up <= 20) {
                    outside = up == 19 ? 1.5 : 0.6;
                    what = Mix(k.id("waxed_oxidized_copper"));
                }
                if (r > outside) {
                    continue;
                }
                const bool shell = up > 14 || r > outside - 1.4 || (up <= 14 && up >= 13);
                k.put(u, h, v, shell ? what : Mix(air));
            }
        }
    }
    k.box(7, kTop + 21, 7, 7, kTop + 24, 7, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    k.box(7, 13, 7, 7, 16, 7, "iron_chain[axis=y]");
    k.put(7, 12, 7, "sea_lantern");
    k.spot("under the clocks", 7, 0, 7);
    // Two small towers where the round corner meets the straight walls.
    for (const auto& [u, v] : {std::pair{15, 2}, std::pair{2, 14}}) {
        for (int h = 1; h <= 24; ++h) {
            const double r = h <= 20 ? 2.3 : h == 21 ? 2.3 : h == 22 ? 1.8 : 1.0;
            for (int a = -2; a <= 2; ++a) {
                for (int b = -2; b <= 2; ++b) {
                    if (std::hypot(a, b) <= r && (h > 8 || k.empty(u + a, h, v + b))) {
                        const bool window = h >= 17 && h <= 18 && (a == 0) != (b == 0);
                        k.put(u + a, h, v + b, h > 20 ? Mix(k.id("waxed_oxidized_copper")) : window ? Mix(k.id("light_blue_stained_glass")) : h % 5 == 0 || h == 19 ? p.trim : p.wall);
                    }
                }
            }
        }
        k.put(u, 25, v, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    }
}

}  // namespace

void build_station(const Town& t) {
    const Paint p = paint_of(t);
    railway(t);
    t.box(207, 0, kFront.z0, 287, 0, 380, t.bluestone);
    const Kit k = t.kit(kFront, Dir::north);
    long_front(k, p);
    inside(k);
    arched_gable(k, p, 33);
    clock_tower(k, p);
    platforms(t);
    concourse(t, p);
    corner(k, p);
    // From the rotunda into the concourse, and doors into the shops.
    k.clear(4, 1, 13, 14, 5, 13);
    k.box(3, 0, 13, 15, 0, 13, "polished_andesite");
    for (int u = 19; u + 8 < k.width() - 3; u += 9) {
        k.clear(u + 3, 1, 0, u + 3, 2, 1);
        k.door(u + 3, 1, 1, Side::back, "dark_oak");
        k.clear(u + 3, 1, 2, u + 3, 2, 2);
    }
    t.box(207, 1, 367, 215, 1, 380, air);
}

}  // namespace melbourne
