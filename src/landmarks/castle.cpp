#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "building/house.hpp"
#include "building/style.hpp"
#include "detail/nature.hpp"
#include "landmarks/landmarks.hpp"
#include "landmarks/shapes.hpp"
#include "landmarks/tower.hpp"

namespace {

constexpr int curtain = 12;  // height of the wall walk; towers have a floor there too
constexpr int keep_top = 36;

class Castle {
public:
    Castle(World& world, const CityPlan& plan, std::uint64_t seed)
        : w_(world), y_(plan.castle_y), x0_(plan.castle.x0 + 5), z0_(plan.castle.z0 + 5), x1_(plan.castle.x1 - 5), z1_(plan.castle.z1 - 5),
          rng_(stream_seed(seed, "castle")), style_(stone_tower(world)) {
        wall_ = w_.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}, {"andesite", 2}, {"stone", 1}});
        foot_ = w_.mix({{"cobblestone", 3}, {"mossy_cobblestone", 2}, {"stone_bricks", 3}, {"andesite", 1}});
        keep_ = w_.mix({{"polished_andesite", 3}, {"stone_bricks", 4}, {"andesite", 2}, {"tuff_bricks", 1}});
        quoin_ = w_.mix({{"polished_diorite", 3}, {"smooth_stone", 1}});
        slate_ = w_.mix({{"deepslate_tiles", 6}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}});
        style_.roof = w_.mix({{"dark_prismarine", 6}, {"oxidized_cut_copper", 1}});
        style_.roof_stairs = "dark_prismarine_stairs";
        style_.banner = "red";
    }

    void build(CityPlan& plan) {
        courtyard(plan);
        curtain_wall();
        towers();
        gatehouse();
        drawbridge(plan);
        keep();
        yard();
    }

private:
    void put(int x, int h, int z, BlockId block) { w_.set(x, y_ + h, z, block); }
    void put(int x, int h, int z, const Mix& mix) { w_.set(x, y_ + h, z, mix.at(x, y_ + h, z)); }
    void put(int x, int h, int z, std::string_view state) { put(x, h, z, w_.id(state)); }

    void courtyard(const CityPlan& plan) {
        const Mix cobbles = w_.mix({{"cobblestone", 3}, {"andesite", 3}, {"stone_bricks", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}});
        const Mix path = w_.mix({{"polished_andesite", 3}, {"stone_bricks", 3}, {"smooth_stone", 1}});
        for (int z = plan.castle.z0; z <= plan.castle.z1; ++z) {
            for (int x = plan.castle.x0; x <= plan.castle.x1; ++x) {
                if (plan.use(x, z) == Use::river) {
                    continue;
                }
                const bool avenue = (std::abs(z - gate_z) <= 3 && x < 262) || (std::abs(x - 258) <= 3 && z > 84 && z < 124);
                put(x, 0, z, avenue ? path : cobbles);
            }
        }
    }

    void curtain_wall() {
        for (int z = z0_ - 3; z <= z1_ + 3; ++z) {
            for (int x = x0_ - 3; x <= x1_ + 3; ++x) {
                // Distance outside (positive) or inside (negative) the wall's middle line.
                const int out = std::max({x0_ - x, x - x1_, z0_ - z, z - z1_});
                if (out < -2 || out > 2) {
                    continue;
                }
                const int along = std::min(x - x0_, x1_ - x) == -out || std::max(x0_ - x, x - x1_) == out ? z : x;
                const Dir in = std::max(x0_ - x, x - x1_) == out ? (x < 256 ? Dir::east : Dir::west) : (z < 88 ? Dir::south : Dir::north);
                if (out == 2) {
                    // Battered foot, buttresses, and the parapet on its brackets.
                    const bool buttress = along % 7 < 2;
                    for (int h = -3; h <= (buttress ? curtain - 3 : 2); ++h) {
                        put(x, h, z, h < 3 ? foot_ : wall_);
                    }
                    put(x, buttress ? curtain - 2 : 3, z, stairs("stone_brick", in));
                    put(x, curtain - 1, z, stairs("stone_brick", in, true));
                    put(x, curtain, z, wall_);
                    put(x, curtain + 1, z, wall_);
                    put(x, curtain + 2, z, along % 4 < 2 ? wall_ : Mix(w_.id("stone_brick_slab[type=bottom]")));
                    continue;
                }
                for (int h = -3; h <= curtain; ++h) {
                    put(x, h, z, h < 3 ? foot_ : wall_);
                }
                if (out == -2) {
                    // A blind arcade breaks up the inner face.
                    const int phase = along % 7;
                    for (int h = 2; h <= 7 + (phase == 3 ? 1 : 0); ++h) {
                        if (phase >= 2 && phase <= 4) {
                            put(x, h, z, air);
                        }
                    }
                    if (phase == 3) {
                        put(x, 6, z, "lantern[hanging=true]");
                        put(x, 7, z, "iron_chain[axis=y]");
                        put(x, 8, z, "iron_chain[axis=y]");
                        put(x, 9, z, wall_);
                    }
                    if (phase == 3) {
                        // An arrow slit through the wall at the back of the niche, one block wide.
                        for (int k = 1; k <= 3; ++k) {
                            for (int h = 3; h <= 5; ++h) {
                                const int sx = x - dx(in) * k, sz = z - dz(in) * k;
                                put(sx, h, sz, k == 3 ? (h == 3 ? "stone_bricks" : "iron_bars") : "air");
                            }
                        }
                    }
                    put(x, curtain + 1, z, "stone_brick_wall");
                }
            }
        }
        // Two broad flights up to the walk.
        flight(w_, x0_ + 20, y_, z1_ - 3, Dir::east, curtain, 1, "stone_brick", wall_);
        flight(w_, x0_ + 20, y_, z1_ - 4, Dir::east, curtain, 1, "stone_brick", wall_);
        for (int i = 4; i < 12; i += 3) {
            // Piers against the open side of the stair.
            for (int h = 1; h < i; ++h) {
                put(x0_ + 20 + i, h, z1_ - 5, h == i - 1 ? Mix(w_.id(stairs("stone_brick", Dir::south))) : wall_);
            }
        }
        put(x0_ + 32, curtain, z1_ - 3, wall_);
        put(x0_ + 32, curtain + 1, z1_ - 2, air);
        put(x0_ + 31, curtain + 1, z1_ - 2, air);
    }

    void towers() {
        struct Spot {
            int x, z, radius, height;
            bool pointed;
            Dir door;
        };
        const int mid_x = (x0_ + x1_) / 2, mid_z = (z0_ + z1_) / 2 + 14;
        // Corner towers stand on two walls. Their way in is cut at the corner that faces the yard, just before `door`
        // going clockwise, which is where the stair leaves the floor clear.
        const std::array spots{Spot{x0_, z0_, 7, 26, true, Dir::south},  Spot{x1_, z0_, 7, 26, true, Dir::west},
                               Spot{x0_, z1_, 7, 26, true, Dir::east},  Spot{x1_, z1_, 7, 26, true, Dir::north},
                               Spot{mid_x, z1_, 5, 20, false, Dir::north}, Spot{x1_, mid_z, 5, 20, false, Dir::west},
                               Spot{mid_x - 30, z0_, 5, 20, false, Dir::south}, Spot{mid_x + 24, z0_, 5, 20, false, Dir::south}};
        for (const Spot& s : spots) {
            std::vector<TowerDoor> walks;
            for (const Dir d : all_dirs) {
                // Where the wall walk meets the tower.
                const int x = s.x + dx(d) * (s.radius + 3), z = s.z + dz(d) * (s.radius + 3);
                if (((x == x0_ || x == x1_) && z >= z0_ && z <= z1_) || ((z == z0_ || z == z1_) && x >= x0_ && x <= x1_)) {
                    walks.push_back({d, y_ + curtain});
                }
            }
            round_tower(w_, s.x, s.z, y_ - 5, y_, y_ + s.height, s.radius, style_, s.pointed, s.door, walks);
            if (s.radius == 7) {
                const int in_x = s.x < 256 ? 1 : -1, in_z = s.z < 88 ? 1 : -1;
                for (int out = 0; out <= 9; ++out) {
                    for (int h = 1; h <= 3; ++h) {
                        if (out >= 4) {
                            put(s.x + in_x * 4, h, s.z + in_z * out, air);
                        } else if (out > 0) {
                            put(s.x + dx(s.door) * (6 + out), h, s.z + dz(s.door) * (6 + out), foot_);  // no pocket inside the curtain
                        }
                    }
                }
            }
        }
        // The Queen's tower, tallest in the city.
        round_tower(w_, 291, 60, y_ - 5, y_, y_ + 68, 7, style_, true, Dir::south);
    }

    void gatehouse() {
        for (const int side : {-1, 1}) {
            round_tower(w_, x0_, gate_z + side * 10, y_ - 5, y_, y_ + 22, 5, style_, true, Dir::east, {{Dir::north, y_ + curtain}, {Dir::south, y_ + curtain}});
        }
        for (int x = x0_ - 5; x <= x0_ + 5; ++x) {
            for (int z = gate_z - 5; z <= gate_z + 5; ++z) {
                const int off = std::abs(z - gate_z);
                const int arch = 8 - off * off / 6;
                for (int h = 1; h <= 18; ++h) {
                    const bool face = x == x0_ - 5 || x == x0_ + 5;
                    const bool room = h > curtain && h < 18 && !face;
                    if (off <= 3 && h <= arch) {
                        put(x, h, z, air);
                    } else if (room) {
                        if (off < 5) {
                            put(x, h, z, air);
                        }
                    } else if (h > curtain + 2 && h < 17 && face && off % 2 == 1 && off < 5) {
                        put(x, h, z, "iron_bars");
                    } else if (off < 5 || h < 18) {
                        put(x, h, z, h == curtain || h == 18 ? quoin_ : wall_);
                    }
                }
                if ((x == x0_ - 5 || x == x0_ + 5) && z % 2 == 0) {
                    put(x, 19, z, wall_);
                }
            }
        }
        for (int z = gate_z - 3; z <= gate_z + 3; ++z) {
            const int off = std::abs(z - gate_z);
            for (int h = 6; h <= 8 - off * off / 6; ++h) {
                put(x0_ - 3, h, z, "iron_bars");
            }
            // Winch for the portcullis in the room above.
            put(x0_ - 3, curtain + 1, z, off < 2 ? "iron_chain[axis=z]" : off == 2 ? "spruce_log[axis=y]" : "air");
            if (off == 3) {
                for (int h = 9; h <= 11; ++h) {
                    put(x0_ - 6, h, z, "red_wool");
                }
                const int jamb = z + (z < gate_z ? -1 : 1);
                put(x0_ - 6, 4, jamb, "lantern[hanging=true]");
                put(x0_ - 6, 5, jamb, stairs("stone_brick", Dir::east, true));
            }
        }
        // A course over the arch on the yard side, with the city's arms in the middle.
        for (int z = gate_z - 4; z <= gate_z + 4; ++z) {
            put(x0_ + 6, 12, z, stairs("stone_brick", Dir::west, true));
            if (std::abs(z - gate_z) <= 1) {
                for (int h = 9; h <= 11; ++h) {
                    put(x0_ + 6, h, z, z == gate_z ? "yellow_wool" : "red_wool");
                }
            }
        }
        put(x0_, 17, gate_z, "lantern[hanging=true]");
    }

    // A wet ditch in front of the gate, and the bridge let down over it on its chains.
    void drawbridge(CityPlan& plan) {
        const int east = plan.castle.x0 - 1, west = east - 3, north = gate_z - 14, south = gate_z + 2;
        for (int z = north - 1; z <= south + 1; ++z) {
            for (int x = west - 1; x <= east + 1; ++x) {
                const bool bridge = z >= gate_z - 4;
                if (x < west || x > east || z < north || z > south) {
                    for (int h = -6; h <= -2; ++h) {
                        put(x, h, z, foot_);
                    }
                    if (z != south + 1 || x < west || x > east) {
                        continue;
                    }
                } else {
                    put(x, -6, z, foot_);
                    put(x, -5, z, "water[level=0]");
                    for (int h = -4; h <= (bridge ? -2 : plan.ground(x, z) - y_ + 1); ++h) {
                        put(x, h, z, air);
                    }
                    if (!bridge) {
                        plan.use(x, z) = Use::apron;  // no tree or lamp may be put here
                    }
                }
                if (bridge) {
                    put(x, -1, z, z == gate_z - 4 || z == south + 1 ? "stripped_dark_oak_log[axis=x]" : "spruce_planks");
                    for (int h = 0; h <= 4; ++h) {
                        put(x, h, z, air);
                    }
                }
            }
        }
        for (const int z : {gate_z - 4, south + 1}) {
            for (int k = 0; k <= 3; ++k) {
                put(west + k, 2 * k, z, "iron_chain[axis=y]");
                put(west + k, 2 * k + 1, z, "iron_chain[axis=y]");
                put(west + k, 2 * k + 2, z, "iron_chain[axis=x]");
            }
        }
        // For whoever falls in.
        for (int h = -4; h <= plan.ground(west - 1, north + 1) - y_; ++h) {
            put(west, h, north + 1, "ladder[facing=east]");
        }
    }

    void keep() {
        constexpr int x0 = 240, x1 = 276, z0 = 50, z1 = 82;
        constexpr std::array floors{0, 6, 18, 24, 30, keep_top};
        const BlockId boards = w_.id("dark_oak_planks"), beam = w_.id("stripped_dark_oak_log[axis=x]");
        for (int h = -4; h <= keep_top + 2; ++h) {
            for (int x = x0 - 1; x <= x1 + 1; ++x) {
                for (int z = z0 - 1; z <= z1 + 1; ++z) {
                    const int out = std::max({x0 - x, x - x1, z0 - z, z - z1});  // 1 just outside
                    const bool ns = z0 - z == out || z - z1 == out;
                    const int along = ns ? x - x0 : z - z0;
                    const int length = ns ? x1 - x0 : z1 - z0;
                    if (out == 1) {
                        // Pilasters and string courses keep the walls from being flat.
                        const bool pilaster = along % 6 == 0 || along < 0 || along > length;
                        const Dir in = ns ? (z < z0 ? Dir::south : Dir::north) : (x < x0 ? Dir::east : Dir::west);
                        if (h <= 1) {
                            put(x, h, z, foot_);
                        } else if (h <= keep_top - 2 && pilaster) {
                            put(x, h, z, quoin_);
                        } else if (h == 2 || h == 6 || h == 18 || h == 30) {
                            put(x, h, z, stairs("stone_brick", in, h > 2));
                        } else if (h == keep_top - 1) {
                            put(x, h, z, stairs("stone_brick", in, true));
                        } else if (h >= keep_top) {
                            if (h < keep_top + 2 || along % 4 < 2) {
                                put(x, h, z, keep_);
                            }
                        }
                    } else if (out >= -1) {
                        if (h > keep_top) {
                            continue;
                        }
                        const int part = (along + 60) % 6;
                        const bool middle = part == 3 || (h > 7 && h < 17 && part >= 2 && part <= 4 && !(h == 16 && part != 3));
                        const bool window = middle && ((h >= 2 && h <= 4) || (h >= 9 && h <= 16) || (h >= 20 && h <= 22) || (h >= 26 && h <= 28) || (h >= 32 && h <= 33));
                        if (window && along > 6 && along < length - 6) {
                            put(x, h, z, out == 0 ? Mix(w_.id(h > 8 && h < 17 ? (h % 3 == 0 ? "red_stained_glass_pane" : h % 3 == 1 ? "yellow_stained_glass_pane" : "blue_stained_glass_pane") : "glass_pane")) : Mix(air));
                        } else {
                            put(x, h, z, keep_);
                        }
                    } else {
                        bool floor = false, under = false;
                        for (const int f : floors) {
                            floor |= h == f;
                            under |= h == f - 1 && f > 0;
                        }
                        const bool checked = h == 6 && (x + z) % 2 == 0;
                        put(x, h, z, floor && h == 0 ? Mix(w_.id("polished_andesite")) : floor ? Mix(checked ? w_.id("polished_blackstone") : h == 6 ? w_.id("polished_diorite") : boards) : under && z % 4 == 2 ? Mix(beam) : h < 0 ? foot_ : Mix(air));
                    }
                }
            }
        }
        // Corner turrets hold the stairs and open onto every floor.
        for (const int tx : {x0 + 2, x1 - 2}) {
            for (const int tz : {z0 + 2, z1 - 2}) {
                const Dir door = tz < 66 ? Dir::south : Dir::north;
                std::vector<TowerDoor> doors;
                for (const int f : floors) {
                    if (f > 0) {
                        doors.push_back({door, y_ + f});
                    }
                }
                round_tower(w_, tx, tz, y_ - 4, y_, y_ + keep_top + 9, 4, style_, true, door, doors);
            }
        }
        // A steep roof within the battlements.
        for (int i = 0; i <= 11; ++i) {
            for (int x = x0 + 5 + i; x <= x1 - 5 - i; ++x) {
                for (int z = z0 + 5 + i; z <= z1 - 5 - i; ++z) {
                    const int in = std::min({x - x0 - 5, x1 - 5 - x, z - z0 - 5, z1 - 5 - z}) - i;
                    if (in > 1) {
                        continue;
                    }
                    const Dir up = x - x0 - 5 == i ? Dir::east : x1 - 5 - x == i ? Dir::west : z - z0 - 5 == i ? Dir::south : Dir::north;
                    const bool corner = in == 0;
                    put(x, keep_top + 1 + i, z, corner ? Mix(w_.id(stairs("deepslate_tile", up))) : slate_);
                }
            }
        }
        // The space under it is a store, entered from the roof walk through a gap in the slates.
        for (int x = x0 + 5; x <= x0 + 8; ++x) {
            put(x, keep_top + 1, 66, air);
            put(x, keep_top + 2, 66, air);
        }
        for (int x = x0 + 12; x <= x1 - 12; x += 3) {
            put(x, keep_top + 1, 62, x % 2 == 0 ? "barrel[facing=up]" : "chest[facing=south]");
            put(x, keep_top + 1, 70, x % 2 == 0 ? "hay_block[axis=x]" : "decorated_pot[facing=north]");
            put(x + 1, keep_top + 1, 70, "white_wool");
        }
        for (const int x : {x0 + 13, x1 - 13}) {
            int h = keep_top + 1;
            while (w_.get(x, y_ + h, 66) == air && h < keep_top + 14) {
                ++h;
            }
            put(x, h - 1, 66, "iron_chain[axis=y]");
            put(x, h - 2, 66, "lantern[hanging=true]");
        }
        // The door, with a porch of steps.
        for (int x = 256; x <= 260; ++x) {
            for (int z = z1 - 1; z <= z1 + 2; ++z) {
                for (int h = 1; h <= 5; ++h) {
                    const int off = std::abs(x - 258);
                    if (off <= 1 && h <= 4 - off) {
                        put(x, h, z, air);
                    } else if (z <= z1 + 1) {
                        put(x, h, z, quoin_);
                    }
                }
            }
        }
        for (const int x : {256, 260}) {
            put(x, 3, z1 + 2, "lantern[hanging=true]");
            put(x, 4, z1 + 2, stairs("stone_brick", Dir::north, true));
        }

        // Ground: kitchen and stores.
        for (int x = x0 + 8; x <= x1 - 8; x += 5) {
            put(x, 1, z0 + 2, "smoker[facing=south]");
            put(x + 1, 1, z0 + 2, "barrel[facing=up]");
            put(x + 1, 2, z0 + 2, "barrel[facing=south]");
            put(x + 2, 1, z0 + 2, "crafting_table");
            put(x, 1, 66, "spruce_slab[type=top]");
            put(x + 1, 1, 66, "spruce_slab[type=top]");
            put(x + 2, 1, 66, "spruce_slab[type=top]");
            put(x + 1, 2, 66, "potted_fern");
            put(x + 1, 5, 66, "lantern[hanging=true]");
            put(x + 1, 5, 58, "lantern[hanging=true]");
            put(x + 1, 5, 74, "lantern[hanging=true]");
        }
        // The great hall: columns, long tables, and the throne at its north end.
        for (int z = z0 + 6; z <= z1 - 6; z += 5) {
            for (const int x : {249, 267}) {
                for (int h = 7; h <= 17; ++h) {
                    put(x, h, z, h == 7 || h == 17 ? "chiseled_quartz_block" : "quartz_pillar[axis=y]");
                }
                for (int h = 11; h <= 14; ++h) {
                    put(x + (x < 258 ? 1 : -1), h, z, h == 14 ? "gold_block" : "red_wool");
                }
            }
            put(258, 17, z, "iron_chain[axis=y]");
            put(258, 16, z, "iron_chain[axis=y]");
            put(258, 15, z, "glowstone");
            for (const Dir d : all_dirs) {
                put(258 + dx(d), 15, z + dz(d), "iron_bars");
                put(258 + dx(d), 14, z + dz(d), "lantern[hanging=true]");
            }
        }
        for (int z = 60; z <= 76; ++z) {
            for (const int x : {253, 263}) {
                put(x, 7, z, "dark_oak_slab[type=top]");
                put(x - 1, 7, z, stairs("dark_oak", Dir::west));
                put(x + 1, 7, z, stairs("dark_oak", Dir::east));
                if (z % 4 == 0) {
                    put(x, 8, z, "candle[candles=3,lit=true]");
                }
            }
        }
        for (int z = z0 + 5; z <= z1 - 3; ++z) {
            for (int x = 257; x <= 259; ++x) {
                put(x, 7, z, "red_carpet");
            }
        }
        for (int x = 254; x <= 262; ++x) {
            for (int z = z0 + 2; z <= z0 + 5; ++z) {
                put(x, 7, z, z == z0 + 5 ? stairs("quartz", Dir::north) : "smooth_quartz");
            }
        }
        for (int h = 8; h <= 13; ++h) {
            for (int x = 256; x <= 260; ++x) {
                put(x, h, z0 + 2, h == 13 || x == 256 || x == 260 ? "gold_block" : "red_wool");
            }
        }
        put(258, 8, z0 + 3, stairs("dark_oak", Dir::north));
        put(257, 8, z0 + 3, "gold_block");
        put(259, 8, z0 + 3, "gold_block");
        // Royal chambers.
        for (const int x : {250, 262}) {
            for (int i = 0; i < 2; ++i) {
                put(x + i, 19, z0 + 2, "red_bed[facing=north,part=head]");
                put(x + i, 19, z0 + 3, "red_bed[facing=north,part=foot]");
            }
            for (const int side : {-1, 2}) {
                for (int h = 19; h <= 22; ++h) {
                    put(x + side, h, z0 + 2, h == 22 ? "red_wool" : "dark_oak_fence");
                }
            }
            put(x + 3, 19, z0 + 2, "chest[facing=south]");
        }
        for (int x = 250; x <= 266; ++x) {
            for (int z = 58; z <= 72; ++z) {
                const bool border = x == 250 || x == 266 || z == 58 || z == 72;
                put(x, 19, z, border ? "yellow_carpet" : "blue_carpet");
            }
        }
        // The library: aisles of books. Above it, the armoury.
        for (int x = 248; x <= 268; x += 4) {
            for (int z = 58; z <= 74; ++z) {
                if (z == 66) {
                    continue;
                }
                for (int h = 25; h <= 27; ++h) {
                    put(x, h, z, "bookshelf");
                }
            }
            put(x + 2, 25, 66, "lectern[facing=south,has_book=false,powered=false]");
            put(x + 2, 29, 62, "lantern[hanging=true]");
            put(x + 2, 29, 70, "lantern[hanging=true]");
            put(x + 2, 23, 66, "lantern[hanging=true]");
            put(x + 2, 35, 66, "lantern[hanging=true]");
            put(x, 31, 60, "anvil[facing=east]");
            put(x, 31, 72, "grindstone[face=floor,facing=north]");
            put(x + 1, 31, 66, "smithing_table");
            put(x + 2, 31, 66, "barrel[facing=up]");
        }
    }

    void yard() {
        // Lodgings for the court and the guard.
        const std::array lots{Lot{214, 112, 226, 126, y_, Dir::north, District::nobles}, Lot{232, 112, 245, 127, y_, Dir::north, District::nobles},
                              Lot{270, 112, 283, 127, y_, Dir::north, District::nobles}, Lot{214, 53, 228, 67, y_, Dir::south, District::nobles}};
        std::size_t next = 0;
        for (const Lot& lot : lots) {
            const std::vector<Style> styles = styles_for(w_, lot.district, lot.width(), lot.depth());
            build_house(w_, lot, styles[next++ % styles.size()], rng_);
        }
        // Stables along the east wall: open stalls under a lean-to roof on rafters.
        for (int z = 78; z <= 96; ++z) {
            for (int x = 291; x <= 299; ++x) {
                const bool post = (z - 78) % 6 == 0;
                const int roof = 4 + (x - 291) / 2;
                for (int h = 1; h <= roof + 1; ++h) {
                    put(x, h, z, air);
                }
                put(x, 0, z, (x * 3 + z) % 4 == 0 ? "hay_block[axis=y]" : "coarse_dirt");
                if (post) {
                    put(x, roof - 1, z, "stripped_spruce_log[axis=x]");
                    if (x > 291 && roof > 4) {
                        put(x, roof - 2, z, "stripped_spruce_log[axis=x]");
                    }
                    if (x == 291) {
                        for (int h = 1; h <= 3; ++h) {
                            put(x, h, z, "stripped_spruce_log[axis=y]");
                        }
                    } else if (x > 292 && x < 299) {
                        put(x, 1, z, "spruce_planks");
                        put(x, 2, z, "spruce_fence");
                    }
                }
                if (x == 299) {
                    // Boards between posts, with an unglazed window over each manger.
                    for (int h = 1; h < roof; ++h) {
                        put(x, h, z, (z - 78) % 3 == 0 ? "stripped_spruce_log[axis=y]" : h == 4 && !post ? "spruce_fence" : "spruce_planks");
                    }
                }
                put(x, roof, z, (x - 291) % 2 == 0 ? "spruce_slab[type=bottom]" : "spruce_slab[type=top]");
                if (x == 298 && !post) {
                    put(x, 1, z, z % 3 == 0 ? "hay_block[axis=x]" : z % 3 == 1 ? "water_cauldron[level=3]" : "composter[level=0]");
                }
                if (x == 295 && (z - 78) % 6 == 3) {
                    put(x, roof - 1, z, "lantern[hanging=true]");
                }
            }
        }
        // The first king, on a plinth where the paths meet.
        for (int a = -3; a <= 3; ++a) {
            for (int b = -3; b <= 3; ++b) {
                const int ring = std::max(std::abs(a), std::abs(b));
                if (ring == 3) {
                    put(258 + a, 1, 100 + b, "stone_brick_slab[type=bottom]");
                } else {
                    put(258 + a, 1, 100 + b, quoin_);
                    if (ring < 2) {
                        put(258 + a, 2, 100 + b, quoin_);
                        put(258 + a, 3, 100 + b, ring == 0 ? quoin_ : Mix(w_.id("polished_diorite_slab[type=bottom]")));
                    }
                }
            }
        }
        for (const int a : {-1, 1}) {
            put(258 + a, 4, 100, "oxidized_copper");
            put(258 + a, 5, 100, "oxidized_copper");
            put(258 + a, 6, 100, "oxidized_cut_copper");
            put(258 + a * 2, 7, 100, "oxidized_cut_copper");
            put(258 + a, 7, 100, "oxidized_copper");
        }
        for (int h = 6; h <= 9; ++h) {
            put(258, h, 100, h == 9 ? "gold_block" : "oxidized_copper");
        }
        for (int h = 4; h <= 12; ++h) {
            put(260, h, 101, h == 12 ? "waxed_lightning_rod[facing=up]" : "dark_oak_fence");
        }
        // A walled rose garden.
        for (int z = 90; z <= 106; ++z) {
            for (int x = 268; x <= 286; ++x) {
                const bool edge = x == 268 || x == 286 || z == 90 || z == 106;
                const bool path = x == 277 || z == 98;
                put(x, 0, z, path ? "gravel" : "grass_block[snowy=false]");
                if (edge && !path) {
                    put(x, 1, z, "flowering_azalea_leaves[persistent=true]");
                } else if (!path) {
                    put(x, 1, z, (x + z) % 3 == 0 ? "red_tulip" : (x + z) % 3 == 1 ? "white_tulip" : "short_grass");
                }
            }
        }
        for (const auto& [x, z] : {std::pair{272, 94}, std::pair{282, 94}, std::pair{272, 102}, std::pair{282, 102}}) {
            grow_tree(w_, x, y_ + 1, z, Tree::cherry, Rng(rng_.bits()));
        }
        // Targets and dummies for the guard.
        for (int x = 218; x <= 234; x += 4) {
            put(x, 1, 72, "spruce_fence");
            put(x, 2, 72, "hay_block[axis=y]");
            put(x, 3, 72, "carved_pumpkin[facing=south]");
            put(x + 2, 1, 70, "hay_block[axis=x]");
            put(x + 2, 2, 70, "target[power=0]");
        }
        for (const auto& [x, z] : {std::pair{230, 84}, std::pair{230, 92}, std::pair{248, 84}, std::pair{248, 92}, std::pair{254, 116}, std::pair{262, 116}}) {
            put(x, 1, z, "stone_brick_wall");
            for (int h = 2; h <= 4; ++h) {
                put(x, h, z, "dark_oak_fence");
            }
            put(x, 5, z, "lantern[hanging=false]");
        }
    }

    static constexpr int gate_z = 88;

    World& w_;
    int y_, x0_, z0_, x1_, z1_;
    Rng rng_;
    TowerStyle style_;
    Mix wall_, foot_, keep_, quoin_, slate_;
};

}  // namespace

void build_castle(World& world, CityPlan& plan, std::uint64_t seed) { Castle(world, plan, seed).build(plan); }
