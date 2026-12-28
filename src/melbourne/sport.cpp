// The Melbourne Cricket Ground with its six light towers, and the tennis arena beside the river.
#include "melbourne/quarters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"

namespace melbourne {

namespace {

using metro::Kit;

// Rings between an inner and an outer oval: 0 at the boundary of the field, 1 at the outside.
struct Bowl {
    int cx, cz;
    double field_x, field_z, outer_x, outer_z;
    double field(int x, int z) const { return std::hypot((x - cx) / field_x, (z - cz) / field_z); }
    double outer(int x, int z) const { return std::hypot((x - cx) / outer_x, (z - cz) / outer_z); }
    double at(int x, int z) const {
        const double inner = field(x, z) - 1, rest = 1 - outer(x, z);
        return inner < 0 ? -1 : rest < 0 ? 2 : inner / (inner + rest + 1e-9);
    }
    bool rim(int x, int z) const { return outer(x, z) <= 1 && (outer(x + 1, z) > 1 || outer(x - 1, z) > 1 || outer(x, z + 1) > 1 || outer(x, z - 1) > 1); }
    double turn_of(int x, int z) const { return (std::atan2((z - cz) / outer_z, (x - cx) / outer_x) + std::numbers::pi) / (2 * std::numbers::pi); }  // 0 to 1
    Dir outward(int x, int z) const {
        const double dx = (x - cx) / field_x, dz = (z - cz) / field_z;
        return std::abs(dx) > std::abs(dz) ? (dx > 0 ? Dir::east : Dir::west) : (dz > 0 ? Dir::south : Dir::north);
    }
};

constexpr Bowl kGround{437, 399, 15.5, 18, 29.6, 32.2};
constexpr double kDeep = 14;   // blocks from the boundary to the outside
constexpr int kUpperFrom = 7;  // where the upper deck begins, and how high it is there
constexpr int kUpperHeight = 8, kRoof = 21;

void playing_field(const Town& t) {
    const int cx = kGround.cx, cz = kGround.cz;
    const BlockId white = t.id("white_concrete"), light = t.id("moss_block"), dark = t.id("grass_block[snowy=false]"), pitch = t.id("smooth_sandstone");
    for (int z = cz - 19; z <= cz + 19; ++z) {
        for (int x = cx - 16; x <= cx + 16; ++x) {
            const double r = kGround.field(x, z);
            if (r > 1) {
                continue;
            }
            const int ax = std::abs(x - cx), az = std::abs(z - cz);
            // Mown in broad stripes. The lines are those of football: boundary, fifty metre arcs, square and circle.
            BlockId what = (z + 200) / 4 % 2 == 0 ? light : dark;
            if ((r > 0.93 && r <= 0.98) || std::abs(std::hypot(ax, az - 16) - 9.5) < 0.5 || (ax == 5 && az <= 5) || (az == 5 && ax <= 5) || std::abs(std::hypot(ax, az) - 2.5) < 0.5) {
                what = white;
            } else if (ax <= 1 && az <= 4) {
                what = pitch;
            } else if ((ax == 2 && az >= 14) || (az == 13 && ax <= 2)) {
                what = white;
            }
            t.set(x, 0, z, what);
            t.clear(x, 1, z, x, 30, z);
        }
    }
    for (const int side : {-1, 1}) {
        for (const auto& [across, high] : {std::pair{-2, 11}, std::pair{2, 11}, std::pair{-5, 7}, std::pair{5, 7}}) {
            t.set(cx + across, 1, cz + side * 16, std::abs(across) == 2 ? "red_concrete" : "blue_concrete");
            t.box(cx + across, 2, cz + side * 16, cx + across, high, cz + side * 16, "white_concrete");
        }
    }
}

void stands(const Town& t) {
    static constexpr std::array<std::string_view, 6> kSeats{"blue_concrete", "blue_concrete", "light_blue_concrete", "green_concrete", "light_gray_concrete", "yellow_concrete"};
    const Mix concrete = t.world().mix({{"light_gray_concrete", 5}, {"smooth_stone", 2}});
    const Bowl& g = kGround;
    for (int z = g.cz - 33; z <= g.cz + 33; ++z) {
        for (int x = g.cx - 30; x <= g.cx + 30; ++x) {
            const double s = g.at(x, z);
            if (s < 0 || s > 1) {
                continue;
            }
            const int d = static_cast<int>(s * kDeep);
            const Dir out = g.outward(x, z);
            const auto sector = static_cast<int>(g.turn_of(x, z) * 34);
            const double part = g.turn_of(x, z) * 34 - sector;
            const bool aisle = part < 0.16;
            // The colours of the seats are mixed, bluer below and paler above.
            const auto seat = [&](int row) {
                const std::uint64_t pick = hash_at(0xace, sector, row / 3, x * 3 + z) % 8;
                return stair(pick < 6 ? kSeats[pick] : "blue_concrete", out);
            };
            t.clear(x, 1, z, x, kRoof + 12, z);
            t.set(x, 0, z, concrete);
            if (d <= kUpperFrom) {
                const int h = 1 + d * 2 / 3;
                t.box(x, 1, z, x, h, z, concrete);
                if (d == 0) {
                    t.set(x, 1, z, sector % 3 == 0 ? "white_concrete" : sector % 3 == 1 ? "blue_concrete" : "yellow_concrete");  // boards round the boundary
                } else {
                    t.set(x, h, z, aisle ? stair("stone_brick", out) : seat(d));
                }
            }
            // Upper deck on columns; behind and below it runs a wide passage all the way round.
            if (d >= kUpperFrom) {
                const int h = kUpperHeight + (d - kUpperFrom);
                t.set(x, h - 1, z, concrete);
                t.set(x, h, z, d == kUpperFrom ? "glass_pane" : aisle ? stair("stone_brick", out) : seat(d + 7));
                if (d == kUpperFrom) {
                    t.set(x, h - 1, z, sector % 4 < 2 ? "blue_concrete" : "white_concrete");
                    t.set(x, h - 2, z, sector % 2 == 0 ? "black_concrete" : "light_blue_concrete");
                } else if (d == kUpperFrom + 1) {
                    t.box(x, 1, z, x, h - 2, z, aisle ? "light_gray_concrete" : "white_concrete");
                } else if (d == 10 && part < 0.2 && sector % 2 == 0) {
                    t.set(x, h - 2, z, "sea_lantern");
                }
            }
            // The roof hangs over both decks, thin at its edge.
            if (d >= 3) {
                const int h = kRoof + (d < 6 ? 0 : d < 11 ? 1 : 2);
                t.set(x, h, z, d == 3 ? slab("white_concrete", true) : std::string(aisle && sector % 2 == 0 ? "light_gray_concrete" : d < 9 ? "white_stained_glass" : "white_concrete"));
                if (d == 4 && part > 0.4 && part < 0.6) {
                    t.set(x, h - 1, z, "sea_lantern");
                }
            }
            if (g.rim(x, z)) {
                const bool pier = sector % 2 == 0 && part < 0.3;
                for (int h = 1; h <= kRoof + 2; ++h) {
                    t.set(x, h, z, pier ? "white_concrete" : h == 7 || h == 13 || h == 19 ? "light_gray_concrete" : h < 7 ? "brown_terracotta" : "light_blue_stained_glass");
                    if (pier) {
                        t.fill(x + dx(out), h, z + dz(out), "white_concrete");
                    }
                }
            }
        }
    }
}

// Four gates lead under the stands to the field, each with a stair up to the front of the upper deck.
void gates(const Town& t) {
    const Bowl& g = kGround;
    for (const Dir way : all_dirs) {
        const bool x_way = dx(way) != 0;
        const int reach = x_way ? 30 : 33;
        for (int out = x_way ? 15 : 17; out <= reach; ++out) {
            const int x = g.cx + dx(way) * out, z = g.cz + dz(way) * out;
            const double s = g.at(x, z);
            for (int side = -1; side <= 1; ++side) {
                const int px = x + (x_way ? 0 : side), pz = z + (x_way ? side : 0);
                t.clear(px, 1, pz, px, s > 0.52 ? 5 : 8, pz);
                if (s >= 0) {
                    t.set(px, 0, pz, "polished_andesite");
                }
            }
            // The stair starts by the outer wall and comes up through the deck.
            const int up = static_cast<int>(kDeep) - static_cast<int>(std::lround(s * kDeep));
            if (s > 0.44 && s < 0.97 && up >= 1 && up <= kUpperHeight) {
                for (int side = 3; side <= 4; ++side) {
                    const int px = x + (x_way ? 0 : side), pz = z + (x_way ? side : 0);
                    t.box(px, 1, pz, px, up, pz, "smooth_stone");
                    t.clear(px, up + 1, pz, px, up + 3, pz);
                    t.set(px, up, pz, stair("polished_andesite", opposite(way)));
                }
                // Its top is a small landing with half a step up to the seats.
                if (up == kUpperHeight - 1) {
                    for (int side = 3; side <= 6; ++side) {
                        const int px = x + (x_way ? 0 : side), pz = z + (x_way ? side : 0);
                        t.box(px, up - 1, pz, px, up, pz, "smooth_stone");
                        t.clear(px, up + 1, pz, px, up + 4, pz);
                        if (side > 4) {
                            t.set(px, up + 1, pz, slab("smooth_stone"));
                        }
                    }
                    t.spot("MCG upper deck", x + (x_way ? 0 : 4), up, z + (x_way ? 4 : 0));
                }
            }
        }
        t.spot("MCG gate", g.cx + dx(way) * (reach - 5), 0, g.cz + dz(way) * (reach - 5));
    }
    // Name and scores on a screen at each end.
    for (const int side : {-1, 1}) {
        const Kit k = t.kit({g.cx - 10, g.cz + side * 25, g.cx + 10, g.cz + side * 25}, side > 0 ? Dir::north : Dir::south);
        k.box(0, 12, 0, 20, 19, 0, "black_concrete");
        write(k, 5, 13, 0, "MCG", side > 0 ? "yellow_concrete" : "white_concrete");
        k.box(1, 13, 0, 3, 17, 0, "blue_concrete");
        k.box(17, 13, 0, 19, 17, 0, "red_concrete");
    }
}

void light_towers(const Town& t) {
    const Bowl& g = kGround;
    for (int n = 0; n < 6; ++n) {
        const double angle = (n + 0.5) * std::numbers::pi / 3;
        const int x = g.cx + static_cast<int>(std::lround(std::cos(angle) * (g.outer_x - 2.0))), z = g.cz + static_cast<int>(std::lround(std::sin(angle) * (g.outer_z - 2.0)));
        constexpr int kHigh = 54;
        for (int h = 1; h <= kHigh; ++h) {
            t.set(x, h, z, "white_concrete");
            if (h < 40) {
                t.set(x + 1, h, z, h % 4 == 0 ? "white_concrete" : "iron_bars");
                t.set(x, h, z + 1, h % 4 == 2 ? "white_concrete" : "iron_bars");
            }
        }
        // The heads lean in over the ground: rows of lamps on a frame.
        const bool wide_x = std::abs(std::sin(angle)) > 0.6;
        const int in_x = wide_x ? 0 : std::cos(angle) > 0 ? -1 : 1, in_z = wide_x ? (std::sin(angle) > 0 ? -1 : 1) : 0;
        for (int row = 0; row < 7; ++row) {
            for (int a = -5; a <= 5; ++a) {
                const int px = x + (wide_x ? a : 0), pz = z + (wide_x ? 0 : a), h = kHigh - 5 + row;
                t.set(px, h, pz, "light_gray_concrete");
                if (row % 2 == 0) {
                    t.set(px + in_x, h, pz + in_z, a % 2 == 0 ? "sea_lantern" : "white_stained_glass");
                }
            }
        }
    }
}

// Rod Laver Arena: a drum of glass and white steel, its roof drawn back, blue court inside.
constexpr Bowl kArena{395, 419, 7, 8.6, 16, 17};

void arena(const Town& t) {
    const Bowl& g = kArena;
    constexpr int kTop = 14;
    const Mix concrete = t.world().mix({{"light_gray_concrete", 5}, {"smooth_stone", 1}});
    for (int z = g.cz - 22; z <= g.cz + 22; ++z) {
        for (int x = g.cx - 21; x <= g.cx + 21; ++x) {
            const double s = g.at(x, z), r = g.outer(x, z);
            if (r > 1) {
                continue;
            }
            t.clear(x, 1, z, x, kTop + 8, z);
            t.set(x, 0, z, concrete);
            const int ax = std::abs(x - g.cx), az = std::abs(z - g.cz);
            const double part = std::fmod(g.turn_of(x, z) * 32, 1.0);
            if (s < 0) {
                const bool line = (ax == 4 && az <= 8) || (az == 8 && ax <= 4) || (az == 4 && ax <= 3) || (ax == 0 && az <= 4);
                t.set(x, 0, z, line ? "white_concrete" : ax <= 4 && az <= 8 ? "blue_concrete" : "light_blue_concrete");
                if (az == 0 && ax <= 5) {
                    t.set(x, 1, z, ax == 5 ? "iron_bars" : "white_stained_glass_pane");
                }
            } else if (const int d = static_cast<int>(s * 9); d < 8) {
                const int h = 1 + d;
                t.box(x, 1, z, x, h, z, concrete);
                t.set(x, h, z, d == 0 ? "blue_concrete" : stair(part < 0.15 ? "stone_brick" : d < 4 ? "light_blue_concrete" : "blue_concrete", g.outward(x, z)));
            }
            if (g.rim(x, z)) {
                for (int h = 1; h <= kTop; ++h) {
                    t.set(x, h, z, part < 0.3 || h == 7 || h == kTop ? "white_concrete" : h < 4 ? "light_gray_concrete" : "light_blue_stained_glass");
                }
            }
            // Two halves of the roof stand open over the court.
            const int rise = static_cast<int>(4 * (1 - r * r));
            if (ax > 6 || az > 11) {
                t.set(x, kTop + 1 + rise, z, (z + 400) % 5 == 0 ? "light_gray_concrete" : "white_concrete");
                if (ax <= 8 && az <= 11) {
                    t.set(x, kTop + 2 + rise, z, "light_gray_concrete");
                }
                if (r < 0.9 && (x + z * 3) % 13 == 0) {
                    t.set(x, kTop + rise, z, "sea_lantern");
                }
            }
        }
    }
    // Ways in from the north and the south, straight through the stands to the court.
    for (const int side : {-1, 1}) {
        for (int out = 8; out <= 18; ++out) {
            for (int a = -1; a <= 1; ++a) {
                if (g.at(g.cx + a, g.cz + side * out) <= 1) {
                    t.clear(g.cx + a, 1, g.cz + side * out, g.cx + a, 4, g.cz + side * out);
                    t.set(g.cx + a, 0, g.cz + side * out, "polished_andesite");
                }
            }
        }
        t.spot("arena court", g.cx + side, 0, g.cz + side * 7);
    }
}

// The stadium in Docklands: a closed box of glass and white steel, its roof two great leaves on four masts.
constexpr Bowl kDocks{59, 333, 10.5, 16, 16.5, 25};

void docklands_stadium(const Town& t) {
    const Bowl& g = kDocks;
    constexpr int kTop = 15;
    for (int z = g.cz - 26; z <= g.cz + 26; ++z) {
        for (int x = g.cx - 17; x <= g.cx + 17; ++x) {
            const double s = g.at(x, z), r = g.outer(x, z);
            if (r > 1) {
                continue;
            }
            t.clear(x, 1, z, x, kTop + 9, z);
            const double part = std::fmod(g.turn_of(x, z) * 28, 1.0);
            if (s < 0) {
                const double f = g.field(x, z);
                t.set(x, 0, z, f > 0.88 && f < 0.96 ? "white_concrete" : z / 3 % 2 == 0 ? "moss_block" : "grass_block[snowy=false]");
            } else {
                t.set(x, 0, z, "smooth_stone");
                if (const int d = static_cast<int>(s * 8); d < 7) {
                    t.box(x, 1, z, x, 1 + d, z, "light_gray_concrete");
                    t.set(x, 1 + d, z, d == 0 ? "red_concrete" : stair(part < 0.15 ? "stone_brick" : d < 4 ? "light_gray_concrete" : "red_concrete", g.outward(x, z)));
                }
            }
            if (g.rim(x, z)) {
                for (int h = 1; h <= kTop; ++h) {
                    t.set(x, h, z, part < 0.25 || h == 5 || h == 10 || h == kTop ? "white_concrete" : h < 5 ? "gray_concrete" : "cyan_stained_glass");
                }
            }
            // The leaves arch across the field and leave a slit of sky between them.
            const double across = static_cast<double>(x - g.cx) / g.outer_x;
            const int h = kTop + 1 + static_cast<int>(std::lround(5 * (1 - across * across)));
            if (std::abs(z - g.cz) > 1) {
                t.set(x, h, z, (x + 100) % 6 == 0 ? "light_gray_concrete" : "white_concrete");
                t.set(x, h - 1, z, r < 0.95 && x % 5 == 0 && z % 6 == 0 ? "sea_lantern" : "white_concrete");
            }
            if (g.rim(x, z)) {
                t.box(x, kTop, z, x, h - 1, z, "white_concrete");
            }
        }
    }
    for (const int sx : {-1, 1}) {
        for (const int sz : {-1, 1}) {
            const int x = g.cx + sx * 13, z = g.cz + sz * 21;
            t.box(x, 1, z, x, 32, z, "white_concrete");
            t.box(x, 28, z - 3, x, 28, z + 3, "iron_bars");
            t.set(x, 33, z, "red_concrete");
        }
    }
    for (const int side : {-1, 1}) {
        for (int out = 9; out <= 17; ++out) {
            for (int a = -1; a <= 1; ++a) {
                if (g.at(g.cx + side * out, g.cz + a) <= 1) {
                    t.clear(g.cx + side * out, 1, g.cz + a, g.cx + side * out, 4, g.cz + a);
                    t.set(g.cx + side * out, 0, g.cz + a, "polished_andesite");
                }
            }
        }
        t.spot("Docklands stadium", g.cx + side * 9, 0, g.cz);
    }
}

}  // namespace

void build_stadium(const Town& t) { docklands_stadium(t); }

void build_sport(const Town& t) {
    playing_field(t);
    stands(t);
    gates(t);
    light_towers(t);
    arena(t);
    // Yarra Park and Birrarung Marr: paths round the grounds and down to the river, and gums.
    const auto grass = [&](int x, int z) { return t.empty(x, 1, z) && t.world().state(t.get(x, 0, z)).contains("grass_block"); };
    for (int z = 367; z <= 486; ++z) {
        for (int x = 352; x <= 467; ++x) {
            const double bank = from_water(x, z);
            const bool round = kGround.outer(x, z) > 1 && std::hypot((x - kGround.cx) / 32.0, (z - kGround.cz) / 34.6) < 1;
            const bool round_arena = kArena.outer(x, z) > 1 && kArena.outer(x, z) < 1.15;
            if (grass(x, z) && (round || round_arena || z < 370 || (bank > 7.5 && bank < 10 && z < 480))) {
                t.set(x, 0, z, t.bluestone);
            }
        }
    }
    t.trees({352, 370, 465, 476}, Plant::gum, 8, [&](int x, int z) { return from_water(x, z) > 11 && grass(x, z) && kGround.outer(x, z) > 1.15 && kArena.outer(x, z) > 1.3; });
}

}  // namespace melbourne
