// What stands apart from ordinary farms, or beside them: winery and press, windmill, glasshouses, nursery, fish ponds,
// smokehouse, hives, the shop by the road and the market hall.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/farm_kit.hpp"

namespace {

// A barrel big enough to stand in, lying along v, with its head towards the room.
void lay_vat(Piecework& p, int u, int y, int v0, int v1, Side head) {
    for (int v = v0; v <= v1; ++v) {
        const bool hoop = v == v0 || v == v1;
        for (int b = 0; b <= 2; ++b) {
            for (int a = -1; a <= 1; ++a) {
                const bool corner = a != 0 && b != 1;
                if (corner && b == 2) {
                    p.f.put(u + a, y + b, v, "dark_oak_slab[type=bottom]");
                } else if (corner) {
                    p.f.put(u + a, y + b, v, p.f.facing("dark_oak_stairs", a < 0 ? Side::right : Side::left, "half=top"));
                } else {
                    p.f.put(u + a, y + b, v, hoop ? p.f.axis("stripped_dark_oak_log", Side::back) : std::string("dark_oak_planks"));
                }
            }
        }
    }
    const int front = head == Side::front ? v0 - 1 : v1 + 1;
    p.f.put(u, y, front, p.f.facing("tripwire_hook", head, "attached=false,powered=false"));  // the tap
}

// An upright tub: planks round a coloured liquid.
void stand_tub(Piecework& p, int cu, int cv, int height, std::string_view full_of) {
    for (int b = -1; b <= 1; ++b) {
        for (int a = -1; a <= 1; ++a) {
            for (int y = 1; y <= height; ++y) {
                p.f.put(cu + a, y, cv + b, a == 0 && b == 0 && y == height ? std::string(full_of) : y == height ? "spruce_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]" : "stripped_spruce_wood[axis=y]");
            }
        }
    }
    p.f.put(cu, height + 1, cv, air);
}

constexpr std::array kGoods{"pumpkin", "melon", "hay_block[axis=y]", "barrel[facing=up,open=false]", "composter[level=7]", "honeycomb_block", "beehive[facing=north,honey_level=0]", "decorated_pot[facing=north,cracked=false,waterlogged=false]"};
constexpr std::array kPots{"potted_poppy", "potted_red_tulip", "potted_oxeye_daisy", "potted_cornflower", "potted_fern", "potted_allium", "potted_azalea_bush"};

}  // namespace

void build_winery(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 6, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2, back = b.v1 - 1;
    cut_opening(p, b, Side::front, c - 1, c + 1, 4);
    fold_doors(p, b, Side::front, c - 1, c + 1, 4);
    hang_door(p, b, Side::left, (b.v0 + b.v1) / 2);
    for (const Side side : all_sides) {
        add_windows(p, b, side, 3, 4);
    }
    // The press hall: tubs of must on the left, the great screw press beside them.
    stand_tub(p, b.u0 + 3, back - 2, 3, "purple_concrete");
    stand_tub(p, b.u0 + 7, back - 2, 3, "magenta_terracotta");
    p.f.put(b.u0 + 5, 1, b.v0 + 2, "smooth_stone");
    for (const int u : {b.u0 + 3, b.u0 + 7}) {
        for (int y = 1; y <= 4; ++y) {
            p.f.put(u, y, b.v0 + 2, "stripped_oak_log[axis=y]");
        }
    }
    for (int u = b.u0 + 3; u <= b.u0 + 7; ++u) {
        p.f.put(u, 5, b.v0 + 2, p.f.axis("stripped_oak_log", Side::right));
    }
    p.f.put(b.u0 + 5, 4, b.v0 + 2, "iron_chain[axis=y,waterlogged=false]");
    p.f.put(b.u0 + 5, 3, b.v0 + 2, "iron_chain[axis=y,waterlogged=false]");
    p.f.put(b.u0 + 5, 2, b.v0 + 2, "heavy_weighted_pressure_plate[power=0]");
    p.f.put(b.u0 + 4, 1, b.v0 + 2, "composter[level=8]");
    p.f.put(b.u0 + 6, 1, b.v0 + 2, "water_cauldron[level=2]");
    // Tasting on the right: a counter with bottles, shelves, tables.
    for (int v = b.v0 + 2; v <= b.v0 + 7; ++v) {
        p.f.put(b.u1 - 3, 1, v, v % 3 == 0 ? "barrel[facing=up,open=false]" : "dark_oak_slab[type=top]");
    }
    for (int v = b.v0 + 1; v <= b.v0 + 8; ++v) {
        p.f.put(b.u1 - 1, 1, v, "barrel[facing=up,open=false]");
        p.f.put(b.u1 - 1, 2, v, v % 2 == 0 ? p.f.facing("chiseled_bookshelf", Side::left, "slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=false,slot_5_occupied=true") : p.f.facing("barrel", Side::left, "open=false"));
    }
    p.f.put(b.u1 - 3, 2, b.v0 + 4, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]");
    // Stairs down to the cellar along the back wall.
    constexpr int kDeep = 6;
    const int top_u = c + 2, side_v = back;
    const Mix stone = p.w.mix({{"stone_bricks", 5}, {"mossy_stone_bricks", 1}, {"cobblestone", 1}});
    for (int v = b.v0; v <= b.v1; ++v) {
        for (int u = b.u0; u <= b.u1; ++u) {
            const bool shell = u == b.u0 || u == b.u1 || v == b.v0 || v == b.v1;
            p.f.put(u, -kDeep, v, stone);
            for (int y = 1 - kDeep; y < 0; ++y) {
                // Two rows of pillars carry shallow arches.
                const bool pillar = (u - b.u0) % 6 == 0 && (v == b.v0 + 4 || v == b.v1 - 4);
                p.f.put(u, y, v, shell || pillar ? stone : Mix(air));
            }
            if (!shell && (u - b.u0) % 6 == 0) {
                p.f.put(u, -1, v, stone);
            }
        }
    }
    for (int i = 0; i < kDeep; ++i) {
        const int u = top_u + i;
        p.f.put(u, -i, side_v, p.f.facing("stone_brick_stairs", Side::left, "half=bottom"));
        for (int y = -i + 1; y <= std::min(3, -i + 4); ++y) {
            p.f.put(u, y, side_v, air);
        }
        for (int y = 1 - kDeep; y < -i; ++y) {
            p.f.put(u, y, side_v, stone);
        }
    }
    p.f.put(top_u - 1, 1, side_v, air);
    for (int u = top_u; u < top_u + kDeep; ++u) {
        p.f.put(u, 1, side_v - 1, "dark_oak_fence");
    }
    for (int u = b.u0 + 2; u + 1 < b.u1; u += 4) {
        lay_vat(p, u + 1, 1 - kDeep, b.v0 + 1, b.v0 + 3, Side::back);
        p.f.put(u + 1, -1, (b.v0 + b.v1) / 2, "lantern[hanging=true]");
        p.f.put(u + 1, 0, (b.v0 + b.v1) / 2, p.stuff.floor);
    }
    for (int u = b.u0 + 1; u < top_u - 1; ++u) {
        for (int y = 1 - kDeep; y <= 3 - kDeep; ++y) {
            p.f.put(u, y, back, p.f.facing("barrel", Side::front, "open=false"));
        }
    }
    p.building("winery", c, 1, b.v0 + 2);
    p.building("wine cellar", c, 1 - kDeep, (b.v0 + b.v1) / 2);
    p.work(FarmWork::pressing, b.u0 + 5, 1, b.v0 + 3, Side::front);
    p.work(FarmWork::tasting, b.u1 - 4, 1, b.v0 + 4, Side::right);
    p.work(FarmWork::selling, b.u1 - 2, 1, b.v0 + 5, Side::left);
}

void build_press_barn(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 5, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2, mv = (b.v0 + b.v1) / 2;
    cut_opening(p, b, Side::front, c - 1, c + 1, 4);
    fold_doors(p, b, Side::front, c - 1, c + 1, 4);
    for (const Side side : all_sides) {
        add_windows(p, b, side, 2, 3);
    }
    // An edge runner: a stone wheel that turns round a post in a round basin. The donkey walks beside it.
    const int cu = b.u0 + 3;
    for (int v = -1; v <= 1; ++v) {
        for (int u = -1; u <= 1; ++u) {
            p.f.put(cu + u, 1, mv + v, u == 0 && v == 0 ? "smooth_stone" : "smooth_stone_slab[type=bottom]");
        }
    }
    p.f.put(cu, 2, mv, "stripped_oak_log[axis=y]");
    p.f.put(cu, 3, mv, p.f.axis("stripped_oak_log", Side::right));
    p.f.put(cu + 1, 2, mv, p.f.facing("grindstone", Side::front, "face=wall"));
    p.f.put(cu + 1, 2, mv, "polished_andesite");
    // Jars and casks of what came out.
    for (int u = c + 2; u < b.u1; ++u) {
        p.f.put(u, 1, b.v1 - 1, u % 2 == 0 ? "decorated_pot[facing=north,cracked=false,waterlogged=false]" : "barrel[facing=up,open=false]");
    }
    for (int v = b.v0 + 2; v < b.v1 - 1; ++v) {
        p.f.put(b.u1 - 1, 1, v, v % 2 == 0 ? "composter[level=6]" : "barrel[facing=up,open=false]");
    }
    p.building("press house", c, 1, b.v0 + 1);
    p.work(FarmWork::pressing, c - 1, 1, mv, Side::left);
}

void build_windmill(Piecework& p) {
    const int cu = p.width / 2, cv = 8;
    constexpr int kTall = 17, kHub = 14;
    const bool dry = p.climate == Climate::dry;
    const Mix wall = dry ? p.w.mix({{"white_terracotta", 5}, {"calcite", 2}, {"smooth_sandstone", 1}}) : p.w.mix({{"calcite", 4}, {"white_concrete", 2}, {"polished_diorite", 1}});
    const Mix planks = p.w.mix({{"spruce_planks", 4}, {"stripped_spruce_wood", 1}});
    const auto radius = [&](int y) { return 5.5 - 1.3 * y / kTall; };
    const std::array floors{0, 5, 11};
    for (int y = 0; y <= kTall; ++y) {
        const double r = radius(y);
        for (int v = -6; v <= 6; ++v) {
            for (int u = -6; u <= 6; ++u) {
                const double d = std::hypot(u, v);
                if (d > r) {
                    continue;
                }
                const bool shell = d > r - 1.15;
                if (shell) {
                    p.f.put(cu + u, y, cv + v, y < 3 ? p.stuff.base : y == 5 || y == 11 || y == kTall ? Mix(p.w.id("stripped_spruce_wood[axis=y]")) : wall);
                } else {
                    p.f.put(cu + u, y, cv + v, std::ranges::contains(floors, y) ? planks : Mix(air));
                }
            }
        }
    }
    // A cap like an upturned boat, with a tail pole at the back.
    for (int k = 0; k <= 3; ++k) {
        for (int v = -6; v <= 5; ++v) {
            for (int u = -5; u <= 5; ++u) {
                if (std::hypot(u, v * 0.88) <= 5.2 - k * 1.35) {
                    p.f.put(cu + u, kTall + 1 + k, cv + v, p.stuff.roof);
                }
            }
        }
    }
    for (int i = 0; i < 5; ++i) {
        p.f.put(cu, kTall - 2 * i, cv + 5 + i / 2, "spruce_fence");
        p.f.put(cu, kTall - 2 * i - 1, cv + 5 + i / 2, "spruce_fence");
    }
    // Door, windows up the front and sides.
    const int door_v = cv - 5;
    p.f.put(cu, 0, door_v, planks);
    p.f.put(cu, 1, door_v, p.f.facing("spruce_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
    p.f.put(cu, 2, door_v, p.f.facing("spruce_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
    p.f.put(cu, 1, door_v + 1, air);
    p.f.put(cu, 2, door_v + 1, air);
    for (const int y : {3, 8}) {
        for (const Side side : {Side::left, Side::right, Side::back}) {
            for (int reach = 6; reach > 2; --reach) {
                const int u = cu + du(side) * reach, v = cv + dv(side) * reach;
                if (p.f.get(u, y, v) != air) {
                    p.f.put(u, y, v, "glass_pane");
                    p.f.put(u, y + 1, v, "glass_pane");
                    break;
                }
            }
        }
    }
    // Sails: four lattices on a wind shaft that runs through to the brake wheel.
    const int plane = cv - 7;
    for (int v = plane; v <= cv + 2; ++v) {
        p.f.put(cu, kHub, v, p.f.axis("stripped_dark_oak_log", Side::back));
    }
    for (int k = 1; k <= 8; ++k) {
        const std::array<std::pair<int, int>, 4> arms{{{k, 0}, {-k, 0}, {0, k}, {0, -k}}};
        for (std::size_t i = 0; i < arms.size(); ++i) {
            const auto [a, h] = arms[i];
            p.f.put(cu + a, kHub + h, plane, a != 0 ? p.f.axis("stripped_spruce_log", Side::right) : std::string("stripped_spruce_log[axis=y]"));
            if (k > 2) {
                // Cloth on the trailing side of each arm.
                for (int wide = 1; wide <= 2; ++wide) {
                    const int cloth_u = a != 0 ? 0 : (h > 0 ? wide : -wide), cloth_h = a != 0 ? (a > 0 ? -wide : wide) : 0;
                    p.f.put(cu + a + cloth_u, kHub + h + cloth_h, plane, k == 5 ? "spruce_fence" : "white_wool");
                }
            }
        }
    }
    // The brake wheel stands on the shaft, and drives the wallower on the upright shaft below it.
    for (int h = -2; h <= 2; ++h) {
        for (int a = -2; a <= 2; ++a) {
            const double d = std::hypot(a, h);
            if (d > 1.5 && d < 2.6 && p.f.get(cu + a, kHub + h, cv - 1) == air) {
                p.f.put(cu + a, kHub + h, cv - 1, "dark_oak_planks");
            } else if (d == 1) {
                p.f.put(cu + a, kHub + h, cv - 1, "dark_oak_fence");
            }
        }
    }
    for (int y = 6; y < kHub; ++y) {
        p.f.put(cu, y, cv, y == 11 ? "dark_oak_planks" : "stripped_dark_oak_log[axis=y]");
    }
    // The great spur wheel, under the upper floor, turns two pairs of stones.
    for (int b = -2; b <= 2; ++b) {
        for (int a = -2; a <= 2; ++a) {
            if (std::hypot(a, b) > 0.5 && std::hypot(a, b) < 2.5) {
                p.f.put(cu + a, 9, cv + b, std::hypot(a, b) > 1.9 ? "dark_oak_slab[type=top]" : "dark_oak_trapdoor[facing=north,half=top,open=false,powered=false,waterlogged=false]");
            }
        }
    }
    for (const int side : {-2, 2}) {
        p.f.put(cu + side, 6, cv, "smooth_stone");
        p.f.put(cu + side, 7, cv, "polished_andesite_slab[type=bottom]");
        p.f.put(cu + side, 8, cv, "hopper[enabled=true,facing=down]");
        p.f.put(cu + side, 4, cv, "hopper[enabled=true,facing=down]");  // the meal spout
        p.f.put(cu + side, 1, cv, side < 0 ? "white_wool" : "barrel[facing=up,open=false]");
    }
    // Ladder up the back, clear of the wheels, and sacks along the wall.
    for (int y = 1; y <= 11; ++y) {
        int v = cv + 5;
        while (v > cv + 1 && p.f.get(cu + 1, y, v) != air && !std::ranges::contains(floors, y)) {
            --v;
        }
        p.f.put(cu + 1, y, cv + 3, p.f.facing("ladder", Side::front, "waterlogged=false"));
        p.f.put(cu + 1, y, cv + 4, wall);
    }
    for (const int u : {cu - 3, cu + 3}) {
        for (const int v : {cv - 2, cv + 2}) {
            p.f.put(u, 1, v, "white_wool");
        }
    }
    p.f.put(cu - 2, 12, cv + 1, "white_wool");
    p.f.put(cu - 1, 4, cv - 1, "lantern[hanging=true]");
    p.f.put(cu - 1, 10, cv + 2, "lantern[hanging=true]");
    p.building("windmill", cu, 1, cv - 2);
    p.building("stone floor", cu, 6, cv - 2);
    p.building("gear floor", cu, 12, cv + 2);
    p.work(FarmWork::milling, cu, 6, cv + 2, Side::front);
    p.work(FarmWork::bagging_grain, cu - 1, 1, cv - 1, Side::left);
}

void build_glasshouse(Piecework& p) {
    const int w = p.width - 1, d = p.depth, c = w / 2;  // an even roof needs a middle
    constexpr int kEaves = 3;
    const std::string frame = p.climate == Climate::dry ? "white_concrete" : "waxed_oxidized_cut_copper";
    const bool channel = p.climate != Climate::cold;
    static constexpr std::array kCrops{"carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=7]"};
    static constexpr std::array kBeds{"red_tulip", "orange_tulip", "white_tulip", "sweet_berry_bush[age=3]", "allium", "blue_orchid", "fern", "poppy"};
    const auto choice = static_cast<std::size_t>(p.rng.pick(0, 7));
    const bool soil = p.rng.chance(0.5);
    for (int v = 0; v < d; ++v) {
        for (int u = 0; u < w; ++u) {
            const int in = std::min(u, w - 1 - u), roof = kEaves + 1 + in;
            const bool rib = v % 4 == 0, end = v == 0 || v == d - 1, side = in == 0;
            for (int y = 1; y <= roof; ++y) {
                const bool surface = y == roof || side || end;
                p.f.put(u, y, v, !surface ? Mix(air) : (rib && (side || y == roof)) || (y == 1 && (side || end)) || (end && u == c) ? Mix(p.w.id(frame)) : Mix(p.w.id("glass")));
            }
            p.f.put(u, 0, v, side || end ? "smooth_stone" : "andesite");
        }
    }
    for (const int v : {0, d - 1}) {
        p.f.put(c, 0, v, "andesite");
        p.f.put(c, 1, v, p.f.facing("birch_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
        p.f.put(c, 2, v, p.f.facing("birch_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
    }
    for (int v = 2; v < d - 2; ++v) {
        for (const int side : {-1, 1}) {
            for (int k = 2; c + side * k > 0 && c + side * k < w - 1; ++k) {
                const int u = c + side * k;
                if (k == 2 && channel) {
                    p.f.put(u, 0, v, "water[level=0]");
                    if (v % 5 == 2) {
                        p.f.put(u, 1, v, "smooth_stone_slab[type=bottom]");
                    }
                } else if (soil && channel) {
                    p.f.put(u, 0, v, "farmland[moisture=7]");
                    p.f.put(u, 1, v, kCrops[(choice + static_cast<std::size_t>(v / 6)) % kCrops.size()]);
                } else {
                    p.f.put(u, 0, v, "coarse_dirt");
                    p.f.put(u, 1, v, kBeds[(choice + static_cast<std::size_t>(v / 4)) % kBeds.size()]);
                }
            }
        }
        if (v % 6 == 4) {
            p.f.put(c, kEaves + 1 + c - 1, v, "iron_chain[axis=y,waterlogged=false]");
            p.f.put(c, kEaves + c - 1, v, "lantern[hanging=true]");
        }
    }
    p.building("glasshouse", c, 1, d / 2);
    p.work(FarmWork::watering, c, 1, 5, Side::left);
    p.work(FarmWork::picking, c, 1, d - 5, Side::right);
}

void build_potting_shed(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 4, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2;
    hang_door(p, b, Side::front, c);
    for (const Side side : all_sides) {
        add_windows(p, b, side, 2, 3);
    }
    for (int u = b.u0 + 1; u < b.u1; ++u) {
        p.f.put(u, 1, b.v1 - 1, u % 3 == 0 ? "crafting_table" : "spruce_slab[type=top]");
        if (u % 3 != 0) {
            p.f.put(u, 2, b.v1 - 1, kPots[static_cast<std::size_t>(u) % kPots.size()]);
        }
    }
    p.f.put(b.u0 + 1, 1, b.v0 + 1, "composter[level=6]");
    p.f.put(b.u1 - 1, 1, b.v0 + 1, "water_cauldron[level=3]");
    p.f.put(b.u1 - 1, 1, b.v0 + 2, "barrel[facing=up,open=false]");
    p.building("potting shed", c, 1, b.v0 + 2);
    p.work(FarmWork::potting, c, 1, b.v1 - 2, Side::back);
}

void build_nursery_beds(Piecework& p) {
    static constexpr std::array kKinds{"oak", "birch", "spruce", "cherry", "flowering_azalea", "jungle"};
    static constexpr std::array kYoung{"potted_oak_sapling", "potted_birch_sapling", "potted_spruce_sapling", "potted_cherry_sapling", "potted_azalea_bush", "potted_jungle_sapling"};
    // Young trees in lines by age: pots, bushes, standards on a stake.
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            p.f.put(u, 1, v, air);
            const bool path = v % 3 == 0 || u == p.width / 2;
            p.f.put(u, 0, v, path ? "packed_mud" : "coarse_dirt");
            if (path || u % 2 != 0) {
                continue;
            }
            const auto kind = static_cast<std::size_t>(v / 3 + (u > p.width / 2 ? 3 : 0)) % kKinds.size();
            const std::string leaves = std::string(kKinds[kind]) + "_leaves[persistent=true]";
            const int age = v / 5;
            if (age == 0) {
                p.f.put(u, 1, v, kYoung[kind]);
            } else if (age == 1) {
                p.f.put(u, 1, v, leaves);
            } else {
                p.f.put(u, 1, v, "spruce_fence");
                p.f.put(u, 2, v, leaves);
                if ((u + v) % 4 == 0) {
                    p.f.put(u, 3, v, leaves);
                }
            }
        }
    }
    p.building("nursery beds", p.width / 2, 1, p.depth / 2);
    p.work(FarmWork::pruning, p.width / 2, 1, 9, Side::left);
    p.work(FarmWork::watering, p.width / 2, 1, 3, Side::right);
}

void build_fish_pond(Piecework& p) {
    const double cu = (p.width - 1) / 2.0, cv = (p.depth - 1) / 2.0;
    const bool cold = p.climate == Climate::cold;
    const Mix shore = p.w.mix({{"grass_block[snowy=false]", 4}, {"coarse_dirt", 1}, {"mossy_cobblestone", 1}});
    const std::uint64_t shape = p.rng.bits();
    const int middle = p.width / 2;
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            const double d = std::hypot((u - cu) / (cu - 1.2), (v - cv) / (cv - 1.2)) + 0.16 * (noise2(shape, u / 4.0, v / 4.0) - 0.5);
            p.f.put(u, 1, v, air);
            if (d >= 1) {
                p.f.put(u, 0, v, shore);
                if (d < 1.12 && !cold && p.rng.chance(0.2)) {
                    p.f.put(u, 1, v, "fern");
                }
                continue;
            }
            const int deep = d < 0.75 ? 3 : 2;
            p.f.put(u, -deep, v, "clay");
            for (int y = 1 - deep; y <= 0; ++y) {
                p.f.put(u, y, v, "water[level=0]");
            }
            if (!cold && d > 0.6 && p.rng.chance(0.08)) {
                p.f.put(u, 1, v, "lily_pad");
            }
            if (d < 0.7 && (u + v) % 7 == 0) {
                p.stall(Beast::fish, u, -1, v, Side::front);
            }
        }
    }
    // A jetty with a net on a frame.
    for (int v = 0; v <= p.depth / 2; ++v) {
        for (int u = middle - 1; u <= middle; ++u) {
            p.f.put(u, 1, v, "spruce_slab[type=bottom]");
        }
        if (v % 3 == 2) {
            for (const int u : {middle - 2, middle + 1}) {
                for (int y = -2; y <= 1; ++y) {
                    p.f.put(u, y, v, y < 1 ? "spruce_log[axis=y]" : "spruce_fence");
                }
            }
        }
    }
    p.building("jetty", middle, 1, p.depth / 2);
    p.work(FarmWork::fishing, middle, 1, p.depth / 2, Side::back);
    p.work(FarmWork::fishing, middle - 1, 1, 4, Side::left);
}

void build_smokehouse(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 4, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2;
    hang_door(p, b, Side::front, c);
    add_windows(p, b, Side::front, 2, 3);
    // Racks along the back over a smouldering fire.
    for (int u = b.u0 + 1; u < b.u1; ++u) {
        if (u % 2 == 0) {
            p.f.put(u, 1, b.v1 - 1, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
            p.f.put(u, 3, b.v1 - 1, "iron_chain[axis=y,waterlogged=false]");
        } else {
            p.f.put(u, 1, b.v1 - 1, "barrel[facing=up,open=false]");
        }
        p.f.put(u, 4, b.v1 - 1, p.beam(Side::right));
    }
    p.f.put(b.u0 + 1, 1, b.v0 + 1, "smoker[facing=" + std::string(name_of(p.f.dir(Side::right))) + ",lit=false]");
    p.f.put(b.u1 - 1, 1, b.v0 + 1, "water_cauldron[level=2]");
    p.building("smokehouse", c, 1, b.v0 + 1);
    p.work(FarmWork::cooking, c, 1, b.v1 - 2, Side::back);
}

void build_shop(Piecework& p) {
    const Walls b{1, 3, p.width - 2, p.depth - 2, 4, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2;
    static constexpr std::array kAwning{"red_wool_slab[type=bottom]", "white_wool_slab[type=bottom]"};
    cut_opening(p, b, Side::front, c - 1, c + 1, 3);
    // Stands of produce on either side of the door, under a striped awning.
    for (int u = b.u0; u <= b.u1; ++u) {
        p.f.put(u, 4, 1, kAwning[static_cast<std::size_t>(u % 2)]);
        p.f.put(u, 4, 2, kAwning[static_cast<std::size_t>(u % 2)]);
        if (u == b.u0 || u == b.u1 || std::abs(u - c) == 3) {
            for (int y = 1; y <= 3; ++y) {
                p.f.put(u, y, 1, "spruce_fence");
            }
        } else if (std::abs(u - c) > 3) {
            p.f.put(u, 1, 2, p.rng.of(kGoods));
            p.f.put(u, 1, 1, u % 2 == 0 ? "spruce_slab[type=bottom]" : "composter[level=6]");
            if (u % 2 == 0) {
                p.f.put(u, 2, 2, p.rng.of(kPots));
            }
        }
        for (int v = 0; v <= 2; ++v) {
            p.f.put(u, 0, v, p.planks());
        }
    }
    add_windows(p, b, Side::left, 2, 3);
    add_windows(p, b, Side::right, 2, 3);
    add_windows(p, b, Side::back, 2, 3);
    // Shelves round the walls, a table of baskets in the middle, and the till.
    for (int u = b.u0 + 1; u < b.u1; ++u) {
        p.f.put(u, 1, b.v1 - 1, p.rng.of(kGoods));
    }
    for (int u = c - 2; u <= c + 2; ++u) {
        p.f.put(u, 1, b.v0 + 3, u % 2 == 0 ? "composter[level=7]" : "barrel[facing=up,open=false]");
    }
    p.f.put(b.u1 - 3, 1, b.v0 + 1, "spruce_slab[type=top]");
    p.f.put(b.u1 - 3, 1, b.v0 + 2, "barrel[facing=up,open=false]");
    p.f.put(b.u1 - 3, 2, b.v0 + 2, p.f.facing("lectern", Side::left, "has_book=false,powered=false"));
    p.building("farm shop", c, 1, b.v0 + 1);
    p.work(FarmWork::selling, b.u1 - 2, 1, b.v0 + 2, Side::left);
    p.work(FarmWork::buying, c - 3, 1, b.v0 + 3, Side::right);
    p.work(FarmWork::buying, c - 4, 1, 0, Side::back);
}

void build_market_hall(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 5, Shape::gable, true};
    raise_shell(p, b);
    // All open: only the posts and the low wall between some of them stay.
    cut_opening(p, b, Side::front, b.u0 + 1, b.u1 - 1, 4);
    cut_opening(p, b, Side::back, b.u0 + 1, b.u1 - 1, 4);
    cut_opening(p, b, Side::left, b.v0 + 1, b.v1 - 1, 4);
    cut_opening(p, b, Side::right, b.v0 + 1, b.v1 - 1, 4);
    const Mix floor = p.w.mix({{"stone_bricks", 3}, {"andesite", 2}, {"polished_andesite", 1}});
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            p.f.put(u, 0, v, floor);
        }
    }
    static constexpr std::array kCloths{"red_carpet", "green_carpet", "yellow_carpet", "blue_carpet", "white_carpet", "orange_carpet"};
    const int middle = (b.v0 + b.v1) / 2;
    int n = p.rng.pick(0, 5);
    for (int u = b.u0; u <= b.u1; u += 4) {
        for (const int v : {b.v0, b.v1}) {
            for (int y = 1; y <= 4; ++y) {
                p.f.put(u, y, v, p.log("y"));
            }
        }
    }
    for (int from = b.u0 + 1; from + 2 < b.u1; from += 4, ++n) {
        if (std::abs(from + 1 - p.width / 2) < 2) {
            continue;  // the way through
        }
        for (const Side side : {Side::front, Side::back}) {
            const int counter = side == Side::front ? b.v0 + 2 : b.v1 - 2;
            for (int k = 0; k < 3; ++k) {
                p.f.put(from + k, 1, counter, "spruce_slab[type=top]");
                p.f.put(from + k, 2, counter, k == 1 ? std::string(kCloths[static_cast<std::size_t>(n) % kCloths.size()]) : std::string(p.rng.of(kGoods)));
            }
            p.f.put(from, 1, side == Side::front ? b.v0 : b.v1, "barrel[facing=up,open=false]");
            p.work(FarmWork::selling, from + 1, 1, counter + dv(side), across(side));
            p.work(FarmWork::buying, from + 1, 1, middle, side);
        }
    }
    p.building("market hall", p.width / 2, 1, middle);
}

void build_beehives(Piecework& p) {
    static constexpr std::array kBlossom{"allium", "cornflower", "poppy", "oxeye_daisy", "lily_of_the_valley"};
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            p.f.put(u, 0, v, "grass_block[snowy=false]");
            p.f.put(u, 1, v, air);
            if (v == p.depth - 2 && u % 2 == 1) {
                p.f.put(u, 1, v, "spruce_slab[type=top]");
                p.f.put(u, 2, v, p.f.facing(p.stuff.wood.starts_with("mangrove") || u % 4 == 1 ? "beehive" : "bee_nest", Side::front, "honey_level=0"));
                p.stall(Beast::bee, u, 2, v - 1, Side::back);
            } else if (v != 1 && p.rng.chance(0.6)) {
                p.f.put(u, 1, v, p.rng.of(kBlossom));
            }
        }
    }
    p.work(FarmWork::beekeeping, p.width / 2, 1, 1, Side::back);
}
