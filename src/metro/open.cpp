// Parks, squares, sports grounds and the green edge of the city.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "metro/pets.hpp"
#include "metro/places.hpp"

namespace metro {

namespace {

constexpr std::array kFlowers{"poppy", "oxeye_daisy", "cornflower", "dandelion", "azure_bluet", "allium", "pink_tulip"};

// Grass with tufts and drifts of flowers.
void meadow(const Kit& kit, int u0, int v0, int u1, int v1, std::uint64_t seed, double cover = 0.3) {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const double roll = unit_at(seed, u, 0, v);
            if (roll < cover && kit.empty(u, 1, v)) {
                const auto drift = static_cast<std::size_t>(noise2(seed ^ 3, u / 6.0, v / 6.0) * 13);
                kit.put(u, 1, v, roll < cover * 0.2 ? kFlowers[drift % kFlowers.size()] : "short_grass");
            }
        }
    }
}

void trees(const Kit& kit, int u0, int v0, int u1, int v1, int every, double chance, std::uint64_t seed, std::array<Tree, 3> kinds) {
    for (int v = v0; v <= v1; v += every) {
        for (int u = u0; u <= u1; u += every) {
            const std::uint64_t own = hash_at(seed, u, 1, v);
            const int tu = std::min(u1, u + static_cast<int>(own % 3)), tv = std::min(v1, v + static_cast<int>(own / 3 % 3));
            if (static_cast<double>(own / 9 % 100) < chance * 100 && kit.world().state(kit.get(tu, 0, tv)).contains("grass_block")) {
                if (const std::string& on = kit.world().state(kit.get(tu, 1, tv)); on.ends_with("grass") || on.contains("daisy") || on.contains("poppy") || on.contains("tulip")) {
                    kit.put(tu, 1, tv, air);
                }
                kit.tree(tu, tv, kinds[own / 900 % 3], own);
            }
        }
    }
}

void fence(const Kit& kit, int u0, int v0, int u1, int v1, std::string_view what, int gate_u) {
    for (int u = u0; u <= u1; ++u) {
        for (const int v : {v0, v1}) {
            if (v != v0 || std::abs(u - gate_u) > 1) {
                kit.put(u, 1, v, what);
            }
        }
    }
    for (int v = v0; v <= v1; ++v) {
        kit.put(u0, 1, v, what);
        kit.put(u1, 1, v, what);
    }
}

// A small hut with a door at the front.
void shed(const Kit& kit, int u, int v, std::string_view wood) {
    const std::string name(wood);
    kit.box(u, 0, v, u + 3, 0, v + 3, name + "_planks");
    kit.ring(u, 1, v, u + 3, 2, v + 3, name + "_planks");
    for (const int a : {u, u + 3}) {
        for (const int b : {v, v + 3}) {
            kit.box(a, 1, b, a, 2, b, "stripped_" + name + "_log[axis=y]");
        }
    }
    kit.door(u + 1, 1, v, Side::back, wood);
    kit.furnish(u + 2, 1, v + 2, "barrel[facing=up]");
    for (int b = v - 1; b <= v + 4; ++b) {
        kit.put(u - 1, 3, b, kit.stairs(name, Side::right));
        kit.put(u + 4, 3, b, kit.stairs(name, Side::left));
        kit.put(u, 4, b, kit.stairs(name, Side::right));
        kit.put(u + 3, 4, b, kit.stairs(name, Side::left));
        kit.put(u + 1, 5, b, name + "_slab[type=bottom]");
        kit.put(u + 2, 5, b, name + "_slab[type=bottom]");
    }
    for (const int b : {v, v + 3}) {
        kit.box(u, 3, b, u + 3, 3, b, name + "_planks");
        kit.box(u + 1, 4, b, u + 2, 4, b, name + "_planks");
    }
}

void bandstand(const Kit& kit, int cu, int cv) {
    for (int v = -5; v <= 5; ++v) {
        for (int u = -5; u <= 5; ++u) {
            const double far = std::hypot(u, v);
            if (far < 4.6) {
                kit.put(cu + u, 1, cv + v, "smooth_quartz");
                kit.put(cu + u, 2, cv + v, air);
                if (far > 3.6 && std::abs(u) > 1 && std::abs(v) > 1) {
                    kit.box(cu + u, 2, cv + v, cu + u, 4, cv + v, "birch_fence");
                } else if (far > 3.9 && v > -3) {
                    kit.put(cu + u, 2, cv + v, "birch_fence");
                }
            }
            for (int h = 0; h < 4; ++h) {
                if (far < 5.4 - h * 1.5 && far >= 5.4 - (h + 1) * 1.5) {
                    kit.put(cu + u, 5 + h, cv + v, "waxed_oxidized_cut_copper");
                }
            }
        }
    }
    kit.box(cu - 1, 1, cv - 5, cu + 1, 1, cv - 5, kit.stairs("smooth_quartz", Side::back));
    kit.put(cu, 9, cv, "waxed_oxidized_lightning_rod[facing=up]");
    kit.put(cu, 7, cv, "lantern[hanging=true]");
    kit.spot("bandstand", cu, 1, cv);
}

}  // namespace

void drive_in(const Kit& kit, const CityLooks& looks, int u0, int u1) {
    constexpr int kPavement = 3;
    for (int v = -kPavement; v < 0; ++v) {
        for (int u = u0; u <= u1; ++u) {
            kit.put(u, 0, v, looks.asphalt);
        }
    }
}

void sports_court(const Kit& kit, int u0, int v0, int u1, int v1, Sport sport) {
    const int mu = (u0 + u1) / 2, mv = (v0 + v1) / 2;
    const std::string_view ground = sport == Sport::basketball ? "orange_terracotta" : sport == Sport::tennis ? "green_terracotta" : "grass_block[snowy=false]";
    const bool long_u = u1 - u0 > v1 - v0;
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const bool edge = u == u0 || u == u1 || v == v0 || v == v1;
            const bool halfway = long_u ? u == mu : v == mv;
            const bool circle = sport != Sport::tennis && std::abs(std::hypot(u - mu, v - mv) - (sport == Sport::football ? 5 : 3)) < 0.5;
            const int from_end = long_u ? std::min(u - u0, u1 - u) : std::min(v - v0, v1 - v), from_axis = std::abs(long_u ? v - mv : u - mu);
            const int box = sport == Sport::football ? 7 : 4;
            const bool area = sport != Sport::tennis && ((from_end == box && from_axis <= box) || (from_end < box && from_axis == box));
            const bool service = sport == Sport::tennis && (from_axis == 0 || from_end == 4);
            kit.put(u, 1, v, air);
            kit.put(u, 0, v, edge || halfway || circle || area || service ? "white_concrete" : sport == Sport::football && (long_u ? u - u0 : v - v0) / 4 % 2 == 0 ? "moss_block" : ground);
        }
    }
    if (sport == Sport::tennis) {
        for (int i = 0; i <= (long_u ? v1 - v0 : u1 - u0); ++i) {
            kit.put(long_u ? mu : u0 + i, 1, long_u ? v0 + i : mv, "iron_bars");
        }
        return;
    }
    for (const int end : {0, 1}) {
        const int u = long_u ? (end == 0 ? u0 : u1) : mu, v = long_u ? mv : (end == 0 ? v0 : v1);
        if (sport == Sport::basketball) {
            kit.box(u, 1, v, u, 4, v, "iron_bars");
            kit.put(u, 5, v, "white_concrete");
            const Side in = long_u ? (end == 0 ? Side::right : Side::left) : (end == 0 ? Side::back : Side::front);
            kit.put(u + du(in), 4, v + dv(in), "iron_trapdoor[facing=north,half=top,open=false]");
        } else {
            // Goals, with a net behind.
            const Side out = long_u ? (end == 0 ? Side::left : Side::right) : (end == 0 ? Side::front : Side::back);
            for (int i = -3; i <= 3; ++i) {
                const int gu = u + (long_u ? 0 : i), gv = v + (long_u ? i : 0);
                for (int h = 1; h <= 3; ++h) {
                    if (h == 3 || std::abs(i) == 3) {
                        kit.put(gu, h, gv, "white_concrete");
                    }
                    kit.put(gu + du(out), h, gv + dv(out), "white_stained_glass_pane");
                }
            }
        }
    }
}

void playground(const Kit& kit, int u0, int v0, int u1, int v1) {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            kit.put(u, 0, v, noise2(77, u / 4.0, v / 4.0) > 0.5 ? "lime_terracotta" : "light_blue_terracotta");
        }
    }
    // Swings.
    kit.box(u0 + 1, 1, v0 + 2, u0 + 1, 4, v0 + 2, "red_concrete");
    kit.box(u0 + 7, 1, v0 + 2, u0 + 7, 4, v0 + 2, "red_concrete");
    kit.box(u0 + 1, 5, v0 + 2, u0 + 7, 5, v0 + 2, "red_concrete");
    for (const int u : {u0 + 3, u0 + 5}) {
        kit.box(u, 2, v0 + 2, u, 4, v0 + 2, "iron_chain[axis=y]");
        kit.put(u, 1, v0 + 2, "spruce_slab[type=top]");
    }
    // A tower to climb, with a slide down.
    if (u1 - u0 >= 10 && v1 - v0 >= 9) {
        const int u = u0 + 2, v = v0 + 6;
        for (const int a : {u, u + 2}) {
            for (const int b : {v, v + 2}) {
                kit.box(a, 1, b, a, 5, b, "yellow_concrete");
            }
        }
        kit.box(u, 3, v, u + 2, 3, v + 2, "spruce_planks");
        kit.box(u, 6, v, u + 2, 6, v + 2, "blue_concrete");
        kit.put(u + 1, 7, v + 1, "blue_concrete");
        for (int h = 1; h <= 3; ++h) {
            kit.put(u + 1, h, v, "spruce_planks");
            kit.put(u + 1, h, v - 1, kit.facing("ladder", Side::front));
        }
        for (int i = 0; i < 3; ++i) {
            kit.put(u + 3 + i, 3 - i, v + 1, kit.stairs("smooth_quartz", Side::left));
        }
        kit.box(u, 4, v + 2, u + 2, 4, v + 2, "yellow_stained_glass_pane");
    }
    // A sandpit and a climbing frame.
    if (u1 - u0 >= 16) {
        kit.ring(u1 - 6, 1, v0 + 1, u1 - 1, 1, v0 + 5, "oak_slab[type=bottom]");
        kit.box(u1 - 5, 0, v0 + 2, u1 - 2, 0, v0 + 4, "smooth_sandstone");
        for (int u = u1 - 6; u <= u1 - 2; u += 2) {
            kit.box(u, 1, v0 + 8, u, 3, v0 + 8, "green_concrete");
        }
        kit.box(u1 - 6, 4, v0 + 8, u1 - 2, 4, v0 + 8, "iron_bars");
    }
}

void build_plaza(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2, cv = depth / 2;
    const Mix light(looks.pavement), dark = kit.world().mix({{"polished_andesite", 3}, {"andesite", 1}});
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const double far = std::hypot(u - cu, v - cv), angle = std::atan2(v - cv, u - cu) / 6.2831853 * 16;
            kit.put(u, 0, v, std::abs(far - 13) < 0.6 || std::abs(far - 20) < 0.6 || (far > 13 && far < 20 && std::abs(angle - std::round(angle)) < 0.12) ? dark : light);
        }
    }
    for (int v = -9; v <= 9; ++v) {
        for (int u = -9; u <= 9; ++u) {
            const double far = std::hypot(u, v);
            if (far < 9.4) {
                kit.put(cu + u, 0, cv + v, "smooth_quartz");
                kit.put(cu + u, 1, cv + v, far > 8.3 || (far > 4.4 && far < 5.4) ? "smooth_quartz" : "water[level=0]");
                if (far > 4.4 && far < 5.4) {
                    kit.put(cu + u, 2, cv + v, "smooth_quartz_slab[type=bottom]");
                }
            }
        }
    }
    // Three strands twist up round a lit column.
    constexpr int kTall = 22;
    const std::string_view strand = looks.character == Character::brick ? "waxed_oxidized_copper" : looks.character == Character::sandstone ? "gold_block" : looks.character == Character::garden ? "dark_prismarine" : "polished_blackstone";
    for (int h = 1; h <= kTall; ++h) {
        const double angle = h * 0.33, r = 3.4 * (1 - h / 30.0);
        kit.put(cu, h, cv, h % 4 == 0 ? "sea_lantern" : "quartz_pillar[axis=y]");
        for (const double turn : {0.0, 2.094, 4.189}) {
            const int u = static_cast<int>(std::lround(std::cos(angle + turn) * r)), v = static_cast<int>(std::lround(std::sin(angle + turn) * r));
            kit.put(cu + u, h, cv + v, strand);
            if (h % 4 == 0) {
                // Struts tie the strands to the column.
                for (int i = 1; i < 4; ++i) {
                    const int su = u * i / 4, sv = v * i / 4;
                    if (kit.empty(cu + su, h, cv + sv)) {
                        kit.put(cu + su, h, cv + sv, strand);
                    }
                }
            }
        }
    }
    // Raised beds with trees and seats against them, and two kiosks.
    for (const int su : {-1, 1}) {
        for (const int sv : {-1, 1}) {
            const int u = cu + su * (width / 2 - 6), v = cv + sv * (depth / 2 - 6);
            kit.box(u - 3, 1, v - 3, u + 3, 1, v + 3, "smooth_quartz");
            kit.box(u - 2, 1, v - 2, u + 2, 1, v + 2, "grass_block[snowy=false]");
            kit.box(u - 2, 0, v - 2, u + 2, 0, v + 2, "dirt");
            kit.tree(u, v, Tree::cherry, hash_at(seed, u, 0, v), 1);
            for (int i = -2; i <= 2; ++i) {
                if (kit.empty(u + i, 2, v + 2)) {
                    kit.put(u + i, 2, v + 2, kFlowers[static_cast<std::size_t>(i + 2)]);
                }
                kit.put(u + i, 1, v - sv * 4, kit.stairs("spruce", sv > 0 ? Side::back : Side::front));
            }
        }
    }
    for (const int side : {-1, 1}) {
        const int u = cu + side * 15, v = cv;
        kit.box(u - 2, 1, v - 2, u + 2, 3, v + 2, "spruce_planks");
        kit.clear(u - 1, 1, v - 1, u + 1, 3, v + 1);
        kit.clear(u - 1, 2, v - 2, u + 1, 3, v - 2);
        kit.door(u, 1, v + 2, Side::front, "spruce");
        pets::water_bowl(kit, u + 3, v - 2);
        kit.furnish(u - 1, 1, v + 1, kit.facing("smoker", Side::front, "lit=true"));
        for (int a = -3; a <= 3; ++a) {
            for (int b = -3; b <= 3; ++b) {
                kit.put(u + a, 4, v + b, (a + 20) % 2 == 0 ? (side < 0 ? "red_wool_slab[type=bottom]" : "blue_wool_slab[type=bottom]") : "white_wool_slab[type=bottom]");
            }
        }
        kit.lamp(cu + side * 11, cv - 11);
        kit.lamp(cu + side * 11, cv + 11);
    }
    kit.spot("plaza", cu, 0, 2);
}

namespace {

void pond_park(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2, cv = depth / 2;
    const BlockId water = kit.id("water[level=0]"), bed = kit.id("clay"), path = kit.id("dirt_path"), edge = kit.id("stone");
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const double far = std::hypot((u - cu) * 0.8, v - cv) + 5 * (noise2(seed, u / 7.0, v / 7.0) - 0.5);
            const bool spoke = (std::abs((u - cu) - (v - cv)) <= 1 || std::abs((u - cu) + (v - cv)) <= 1) && far > 13;
            if (far < 10) {
                kit.put(u, 0, v, water);
                kit.put(u, -1, v, bed);
                if (far < 8 && unit_at(seed, u, 5, v) < 0.06) {
                    kit.put(u, 1, v, "lily_pad");
                }
            } else if (far < 10.7 && unit_at(seed, u, 6, v) < 0.5) {
                kit.put(u, 0, v, edge);
            } else if ((far > 13.5 && far < 16.2) || spoke) {
                kit.put(u, 0, v, path);
            }
        }
    }
    // A bridge over the water.
    for (int u = cu - 14; u <= cu + 14; ++u) {
        for (int v = cv - 1; v <= cv + 1; ++v) {
            const bool over = std::abs(u - cu) <= 12;
            kit.put(u, 1, v, over ? kit.id("spruce_slab[type=bottom]") : air);
            if (!over) {
                kit.put(u, 0, v, path);
            }
        }
        if (std::abs(u - cu) <= 11) {
            for (const int v : {cv - 2, cv + 2}) {
                kit.put(u, 1, v, "spruce_fence");
                kit.put(u, 0, v, kit.get(u, 0, v) == water ? "spruce_planks" : "grass_block[snowy=false]");
            }
        }
    }
    kit.spot("park bridge", cu, 0, cv);
}

void formal_park(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2, cv = depth / 2;
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const int a = std::abs(u - cu), b = std::abs(v - cv);
            const bool walk = a <= 1 || b <= 1 || std::hypot(a, b) < 7.5 || (std::max(a - (width / 2 - 5), b - (depth / 2 - 5)) == 0 && a <= width / 2 - 5 && b <= depth / 2 - 5);
            if (walk) {
                kit.put(u, 0, v, "dirt_path");
                continue;
            }
            // Clipped hedges round beds of one colour each.
            const int pa = (a - 2) % 9, pb = (b - 2) % 9;
            if (a < width / 2 - 6 && b < depth / 2 - 6) {
                if (pa == 0 || pb == 0 || pa == 7 || pb == 7) {
                    if (pa != 8 && pb != 8 && !(pa == 3 || pb == 3)) {
                        kit.put(u, 1, v, "azalea_leaves[persistent=true]");
                    }
                } else if (pa < 7 && pb < 7) {
                    kit.put(u, 1, v, kFlowers[(static_cast<std::size_t>((a - 2) / 9) * 2 + static_cast<std::size_t>((b - 2) / 9) + seed) % kFlowers.size()]);
                }
            }
        }
    }
    bandstand(kit, cu, cv);
    for (const int su : {-1, 1}) {
        for (const int sv : {-1, 1}) {
            kit.bench(cu + su * 9, 1, cv + sv * 2, sv > 0 ? Side::back : Side::front);
        }
    }
}

}  // namespace

void build_park(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.lawn);
    if (seed % 2 == 0) {
        pond_park(kit, seed);
    } else {
        formal_park(kit, seed);
    }
    if (depth > 45) {
        playground(kit, width - 20, depth - 14, width - 3, depth - 3);
    }
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            if (kit.empty(u, 1, v) && kit.world().state(kit.get(u, 0, v)).contains("grass_block") && unit_at(seed, u, 2, v) < 0.25) {
                kit.put(u, 1, v, unit_at(seed, u, 3, v) < 0.15 ? kFlowers[seed % kFlowers.size()] : "short_grass");
            }
        }
    }
    trees(kit, 2, 2, width - 5, depth - 5, 7, 0.7, seed, {Tree::oak, Tree::birch, Tree::willow});
    for (int u = 6; u < width - 4; u += 12) {
        for (const int v : {5, depth - 6}) {
            if (kit.empty(u, 1, v) && kit.empty(u, 5, v)) {
                kit.lamp(u, v, 4);
            }
        }
    }
    kit.spot("park", width / 2, 0, 1);
}

void build_stadium(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    static constexpr std::array kTeams{"blue", "red", "green", "orange"};
    const std::string team = kTeams[seed % kTeams.size()];
    const BlockId seat = kit.id(kit.stairs(team == "blue" ? "blue_concrete" : team + "_concrete", Side::back)), white = kit.id("white_concrete"), wall = kit.id("light_gray_concrete");
    const double cu = (width - 1) / 2.0, cv = (depth - 1) / 2.0;
    constexpr int kTiers = 10, kRunning = 2;
    // A rounded rectangle: how many blocks a cell lies outside the pitch.
    const double half_u = cu - kTiers - kRunning - 1, half_v = cv - kTiers - kRunning - 1;
    constexpr double kRound = 6;
    const auto outside = [&](int u, int v) {
        const double a = std::max(0.0, std::abs(u - cu) - half_u + kRound), b = std::max(0.0, std::abs(v - cv) - half_v + kRound);
        return std::hypot(a, b) - kRound;
    };
    const int gate = static_cast<int>(cu);
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const double out = outside(u, v);
            const int tier = static_cast<int>(std::floor(out)) - kRunning;
            if (tier < 0) {
                kit.put(u, 0, v, out > 0.5 ? "orange_terracotta" : "grass_block[snowy=false]");
                continue;
            }
            if (tier > kTiers) {
                continue;
            }
            const bool aisle = (std::abs(u - gate) % 9 == 4 && std::abs(v - cv) > half_v) || (static_cast<int>(std::abs(v - cv)) % 9 == 4 && std::abs(u - cu) > half_u);
            const bool passage = std::abs(u - gate) <= 1;
            if (tier == kTiers) {
                // The outer wall, with arches of glass between piers.
                const bool pier = (u + v) % 4 == 0;
                for (int h = 1; h <= kTiers + 3; ++h) {
                    kit.put(u, h, v, h > kTiers + 1 ? kit.id(team + "_concrete") : pier || h % 4 == 0 ? white : kit.id("light_blue_stained_glass"));
                }
            } else {
                for (int h = 1; h <= tier; ++h) {
                    kit.put(u, h, v, wall);
                }
                if (aisle) {
                    kit.put(u, tier + 1, v, "smooth_stone_slab[type=bottom]");
                } else {
                    const Side up = std::abs(v - cv) - half_v > std::abs(u - cu) - half_u ? (v > cv ? Side::back : Side::front) : (u > cu ? Side::right : Side::left);
                    kit.put(u, tier + 1, v, up == Side::back ? Mix(seat) : (u + v) / 7 % 3 == 0 ? Mix(kit.id(kit.stairs("white_concrete", up))) : Mix(kit.id(kit.stairs(team + "_concrete", up))));
                }
            }
            // A roof over the upper rows.
            if (tier >= kTiers - 5 && tier <= kTiers) {
                kit.put(u, kTiers + 6 + (kTiers - tier) / 3, v, tier % 3 == 1 ? "white_stained_glass" : "white_concrete");
                if (tier == kTiers && (u + v) % 8 == 0) {
                    kit.box(u, kTiers + 4, v, u, kTiers + 5, v, "iron_block");
                }
                if (tier == kTiers - 5 && (u + v) % 6 == 0) {
                    kit.put(u, kTiers + 6, v, "sea_lantern");
                }
            }
            if (passage) {
                kit.clear(u, 1, v, u, 3, v);
                if (tier > 3) {
                    kit.put(u, 4, v, wall);
                }
            }
        }
    }
    const int pu = static_cast<int>(half_u) - 1, pv = static_cast<int>(half_v) - 1;
    sports_court(kit, gate - pu, static_cast<int>(cv) - pv, gate + pu, static_cast<int>(cv) + pv, Sport::football);
    kit.spot("stadium pitch", gate + 1, 0, static_cast<int>(cv) + 1);
    // The seats are reached from the running track, up the aisles.
    kit.spot("stadium seats", gate + 4, kTiers - 3, static_cast<int>(cv + half_v) + kRunning + kTiers - 3);
    for (const int u : {2, width - 3}) {
        for (const int v : {2, depth - 3}) {
            kit.box(u, 1, v, u, 24, v, "iron_block");
            for (int a = -1; a <= 1; ++a) {
                kit.put(u + a, 25, v, "sea_lantern");
                kit.put(u + a, 26, v, "sea_lantern");
                kit.put(u + a, 27, v, "smooth_stone_slab[type=bottom]");
            }
        }
    }
}

namespace {

void allotments(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = std::min(kit.depth(), 50);
    fence(kit, 1, 1, width - 2, depth - 2, "spruce_fence", width / 2);
    kit.box(width / 2 - 1, 0, 0, width / 2 + 1, 0, depth - 4, "dirt_path");
    static constexpr std::array kCrops{"wheat[age=7]", "carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=5]"};
    int number = 0;
    for (int v = 4; v + 9 < depth - 2; v += 11) {
        kit.box(3, 0, v - 1, width - 4, 0, v - 1, "dirt_path");
        for (int u = 3; u + 9 < width - 2; u += 11) {
            if (u + 9 >= width / 2 - 1 && u <= width / 2 + 1) {
                u = width / 2 - 8;  // continue on the far side of the path
                continue;
            }
            const std::uint64_t own = hash_at(seed, number++, 0, 0);
            if (own % 4 == 0) {
                shed(kit, u + 1, v + 2, own % 8 == 0 ? "spruce" : "oak");
                kit.put(u + 7, 1, v + 2, "composter[level=8]");
                kit.put(u + 7, 1, v + 4, "water_cauldron[level=3]");
                kit.furnish(u + 7, 1, v + 6, "hay_block[axis=y]");
                kit.put(u + 8, 1, v + 7, "flowering_azalea");
                continue;
            }
            // A channel of water down the middle keeps every row wet.
            for (int b = 0; b < 8; ++b) {
                for (int a = 0; a < 9; ++a) {
                    if (a == 4) {
                        kit.put(u + a, 0, v + b, b == 0 || b == 7 ? "oak_planks" : "water[level=0]");
                    } else {
                        kit.put(u + a, 0, v + b, "farmland[moisture=7]");
                        kit.put(u + a, 1, v + b, kCrops[(own + static_cast<std::uint64_t>(a / 2)) % kCrops.size()]);
                    }
                }
            }
            kit.put(u + 4, 1, v, "oak_fence");
            kit.put(u + 4, 2, v, "carved_pumpkin[facing=south]");
        }
    }
    kit.spot("allotments", width / 2, 0, 3);
}

void pitches(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    const int right = std::min(width - 3, 50);
    sports_court(kit, 4, 4, right, 28, Sport::football);
    for (int u = 6; u < right - 3; u += 4) {
        kit.put(u, 1, 31, kit.stairs("spruce", Side::back));
        kit.put(u + 1, 1, 31, kit.stairs("spruce", Side::back));
    }
    sports_court(kit, 4, 35, 16, 49, Sport::tennis);
    sports_court(kit, 20, 35, 32, 49, Sport::basketball);
    // The clubhouse.
    const int u0 = 36, u1 = std::min(width - 3, 48);
    if (u1 - u0 > 8) {
        kit.box(u0, 0, 36, u1, 0, 44, "oak_planks");
        kit.ring(u0, 1, 36, u1, 3, 44, "white_concrete");
        kit.box(u0 + 2, 2, 36, u1 - 2, 2, 36, "glass");
        kit.box(u0 - 1, 4, 34, u1 + 1, 4, 45, "spruce_slab[type=bottom]");
        for (int u = u0; u <= u1; u += 4) {
            kit.box(u, 1, 34, u, 3, 34, "spruce_fence");
        }
        kit.door(u0 + 1, 1, 36, Side::back, "spruce");
        kit.box(u0 + 3, 1, 42, u1 - 2, 1, 42, "spruce_planks");
        kit.put(u0 + 4, 3, 40, "lantern[hanging=true]");
        kit.spot("clubhouse", u0 + 1, 0, 38);
    }
    for (const int u : {2, right + 1}) {
        for (const int v : {8, 24}) {
            kit.lamp(u, v, 9);
        }
    }
    trees(kit, 3, depth - 5, width - 6, depth - 3, 7, 0.8, seed, {Tree::oak, Tree::birch, Tree::oak});
}

void wood(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            // Two paths wander through and cross.
            const double a = u - width / 2.0 - 9 * std::sin(v / 11.0), b = v - depth * 0.55 - 7 * std::sin(u / 13.0 + 1);
            if (std::abs(a) < 1.6 || std::abs(b) < 1.4) {
                kit.put(u, 0, v, unit_at(seed, u, 1, v) < 0.2 ? "coarse_dirt" : "dirt_path");
            } else if (noise2(seed, u / 8.0, v / 8.0) > 0.62) {
                kit.put(u, 0, v, "podzol[snowy=false]");
            }
        }
    }
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const std::string& ground = kit.world().state(kit.get(u, 0, v));
            if (ground.contains("grass_block") || ground.contains("podzol")) {
                const double roll = unit_at(seed, u, 2, v);
                if (roll < 0.22) {
                    kit.put(u, 1, v, roll < 0.1 ? "fern" : roll < 0.19 ? "short_grass" : "lily_of_the_valley");
                } else if (roll > 0.993) {
                    kit.put(u, 1, v, "mossy_cobblestone");
                }
            }
        }
    }
    trees(kit, 1, 1, width - 4, depth - 4, 6, 0.82, seed, {Tree::oak, Tree::birch, Tree::spruce});
    const int bench_v = depth / 3, bench_u = static_cast<int>(width / 2.0 + 9 * std::sin(bench_v / 11.0)) + 3;
    kit.bench(bench_u, 1, bench_v, Side::right);
}

void paddock(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = std::min(kit.depth(), 54);
    fence(kit, 2, 2, width - 3, depth - 4, "oak_fence", width / 2);
    kit.put(width / 2 - 1, 1, 2, kit.facing("oak_fence_gate", Side::front, "open=true"));
    kit.put(width / 2, 1, 2, kit.facing("oak_fence_gate", Side::front, "open=true"));
    kit.put(width / 2 + 1, 1, 2, kit.facing("oak_fence_gate", Side::front, "open=true"));
    kit.box(width / 2 - 1, 0, 0, width / 2 + 1, 0, 30, "dirt_path");
    // Stables: a long timber barn with stalls on both sides of a walk.
    const int u0 = width / 2 - 10, u1 = width / 2 + 10, v0 = 31, v1 = 43;
    kit.box(u0, 0, v0, u1, 0, v1, "coarse_dirt");
    kit.ring(u0, 1, v0, u1, 4, v1, "spruce_planks");
    for (int u = u0; u <= u1; u += 5) {
        for (const int v : {v0, v1}) {
            kit.box(u, 1, v, u, 4, v, "stripped_dark_oak_log[axis=y]");
        }
    }
    kit.clear(width / 2 - 1, 1, v0, width / 2 + 1, 3, v0);
    for (int low = v0 - 1, high = v1 + 1, h = 5; low <= high; ++low, --high, ++h) {
        for (int u = u0 - 1; u <= u1 + 1; ++u) {
            kit.put(u, h, low, low == high ? "dark_oak_planks" : kit.stairs("dark_oak", Side::back));
            kit.put(u, h, high, low == high ? "dark_oak_planks" : kit.stairs("dark_oak", Side::front));
        }
        for (const int u : {u0, u1}) {
            for (int v = low + 1; v < high; ++v) {
                kit.put(u, h, v, "spruce_planks");
            }
        }
    }
    for (int u = u0 + 5; u < u1; u += 5) {
        if (std::abs(u - width / 2) > 1) {
            kit.box(u, 1, v0 + 5, u, 1, v1 - 1, "oak_fence");
        }
        kit.furnish(u - 2, 1, v1 - 1, "hay_block[axis=y]");
    }
    kit.put(width / 2, 4, v0 + 4, "oak_planks");
    kit.box(width / 2, 4, v0 + 1, width / 2, 4, v1 - 1, "stripped_dark_oak_log[axis=z]");
    kit.put(width / 2, 3, v0 + 4, "lantern[hanging=true]");
    kit.spot("stables", width / 2, 0, v0 + 3);
    // Jumps for the horses and a trough.
    for (int n = 0; n < 4; ++n) {
        const int u = 7 + n % 2 * (width - 20), v = 9 + n / 2 * 11;
        static constexpr std::array kRails{"red_concrete_slab[type=top]", "white_concrete_slab[type=top]"};
        for (int i = 0; i < 6; ++i) {
            kit.put(u + i, 1, v, i == 0 || i == 5 ? "white_concrete" : kRails[static_cast<std::size_t>(i) % 2]);
        }
    }
    kit.put(5, 1, 28, "water_cauldron[level=3]");
    kit.put(6, 1, 28, "water_cauldron[level=3]");
    meadow(kit, 3, 3, width - 4, depth - 5, seed, 0.2);
}

void orchard(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = std::min(kit.depth(), 54);
    fence(kit, 1, 1, width - 2, depth - 3, "stone_brick_wall", width / 2);
    kit.box(width / 2 - 1, 0, 0, width / 2 + 1, 0, depth - 5, "dirt_path");
    for (int v = 6; v < depth - 6; v += 7) {
        for (int u = 5; u < width - 4; u += 7) {
            if (std::abs(u - width / 2) > 3) {
                kit.tree(u, v, v % 2 == 0 ? Tree::cherry : Tree::oak, hash_at(seed, u, 0, v));
            }
        }
    }
    shed(kit, width / 2 + 4, depth - 9, "oak");
    for (int i = 0; i < 4; ++i) {
        kit.put(width / 2 - 4 - i, 1, depth - 7, i % 2 == 0 ? "hay_block[axis=y]" : "barrel[facing=up]");
    }
    meadow(kit, 2, 2, width - 3, depth - 4, seed, 0.3);
    kit.spot("orchard", width / 2, 0, 4);
}

void pond(const Kit& kit, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2, cv = depth / 2 + 2;
    for (int v = 0; v < depth; ++v) {
        for (int u = 0; u < width; ++u) {
            const double far = std::hypot((u - cu) / 1.15, v - cv) + 9 * (noise2(seed, u / 9.0, v / 9.0) - 0.5);
            if (far < 17) {
                kit.put(u, 0, v, "water[level=0]");
                kit.put(u, -1, v, far < 13 ? "water[level=0]" : "clay");
                kit.put(u, -2, v, far < 13 ? "clay" : "dirt");
                if (far > 13 && unit_at(seed, u, 4, v) < 0.12) {
                    kit.put(u, 1, v, "lily_pad");
                }
            } else if (far < 18 && unit_at(seed, u, 4, v) < 0.35) {
                kit.put(u, 1, v, "sugar_cane[age=0]");
                kit.put(u, 2, v, "sugar_cane[age=0]");
            } else if (std::abs(far - 21) < 1.3) {
                kit.put(u, 0, v, "dirt_path");
            }
        }
    }
    // Sugar cane needs water right beside it.
    const BlockId water = kit.id("water[level=0]"), cane = kit.id("sugar_cane[age=0]");
    for (int v = 1; v < depth - 1; ++v) {
        for (int u = 1; u < width - 1; ++u) {
            if (kit.get(u, 1, v) == cane && std::ranges::none_of(all_sides, [&](Side s) { return kit.get(u + du(s), 0, v + dv(s)) == water; })) {
                kit.clear(u, 1, v, u, 2, v);
            }
        }
    }
    // A jetty from the street side.
    kit.box(cu - 1, 0, 0, cu + 1, 0, cv - 13, "dirt_path");
    kit.box(cu - 1, 1, cv - 13, cu + 1, 1, cv - 4, "spruce_slab[type=bottom]");
    for (int v = cv - 12; v <= cv - 4; v += 4) {
        for (const int u : {cu - 2, cu + 2}) {
            kit.box(u, -1, v, u, 1, v, "spruce_log[axis=y]");
            kit.put(u, 2, v, "lantern[hanging=false]");
        }
    }
    trees(kit, 2, 2, width - 5, depth - 5, 8, 0.55, seed, {Tree::willow, Tree::birch, Tree::oak});
    kit.spot("jetty", cu, 0, cv - 5);
}

void solar_farm(const Kit& kit) {
    const int width = kit.width(), depth = std::min(kit.depth(), 52);
    fence(kit, 2, 2, width - 3, depth - 3, "iron_bars", width / 2);
    kit.box(width / 2 - 1, 0, 0, width / 2 + 1, 0, depth - 5, "dirt_path");
    for (int v = 6; v < depth - 8; v += 5) {
        for (int u = 5; u < width - 5; ++u) {
            if (std::abs(u - width / 2) <= 2) {
                continue;
            }
            // Each row leans towards the light.
            kit.put(u, 1, v, "deepslate_tile_slab[type=top]");
            kit.put(u, 2, v + 1, "deepslate_tile_slab[type=bottom]");
            if (u % 5 == 0) {
                kit.put(u, 1, v + 1, "iron_bars");
            }
        }
    }
    kit.box(width / 2 - 2, 1, depth - 7, width / 2 + 2, 3, depth - 5, "light_gray_concrete");
    kit.box(width / 2 - 2, 4, depth - 7, width / 2 + 2, 4, depth - 5, "smooth_stone_slab[type=bottom]");
    kit.put(width / 2, 2, depth - 8, "yellow_concrete_slab[type=top]");
    kit.spot("solar farm", width / 2, 0, 5);
}

}  // namespace

void build_outskirts(const Kit& kit, const CityLooks&, BlockUse use, std::uint64_t seed) {
    switch (use) {
        case BlockUse::allotments: allotments(kit, seed); break;
        case BlockUse::pitches: pitches(kit, seed); break;
        case BlockUse::paddock: paddock(kit, seed); break;
        case BlockUse::orchard: orchard(kit, seed); break;
        case BlockUse::pond: pond(kit, seed); break;
        case BlockUse::solar: solar_farm(kit); break;
        default: wood(kit, seed); break;
    }
}

}  // namespace metro
