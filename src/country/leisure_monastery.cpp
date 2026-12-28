// A walled monastery: a church with a tower, a cloister with the brothers' or sisters' rooms round it, and the gardens
// that feed the house.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

struct Stone {
    std::string_view skin, trim, roof, pillar, glass_a, glass_b;
    Mix wall, base, roof_fill;
};

class Monastery {
public:
    Monastery(World& world, const Atlas& atlas, const Site& site) : p_(world, atlas, site, "monastery"), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), w_(world) {
        const Mix cobble = w_.mix({{"cobblestone", 3}, {"stone", 2}, {"andesite", 1}, {"mossy_cobblestone", 1}});
        const int pick = p_.climate() == Climate::dry ? 0 : rng_.pick(1, 3);
        if (pick == 0) {
            s_ = {"sandstone", "smooth_sandstone", "red_sandstone", "chiseled_sandstone", "orange", "yellow", w_.mix({{"smooth_sandstone", 4}, {"sandstone", 2}, {"cut_sandstone", 1}}), w_.mix({{"cut_sandstone", 1}}), w_.mix({{"smooth_red_sandstone", 1}})};
        } else if (pick == 1) {
            s_ = {"stone", "stone_brick", "deepslate_tile", "polished_andesite", "blue", "light_blue", w_.mix({{"stone_bricks", 6}, {"andesite", 2}, {"stone", 1}, {"cracked_stone_bricks", 1}}), cobble, w_.mix({{"deepslate_tiles", 7}, {"cracked_deepslate_tiles", 1}})};
        } else if (pick == 2) {
            s_ = {"white", "stone_brick", "brick", "polished_andesite", "red", "yellow", w_.mix({{"calcite", 6}, {"white_concrete", 2}, {"diorite", 1}}), cobble, w_.mix({{"bricks", 5}, {"granite", 1}})};
        } else {
            s_ = {"brick", "sandstone", "dark_prismarine", "cut_sandstone", "green", "lime", w_.mix({{"bricks", 6}, {"granite", 1}}), cobble, w_.mix({{"dark_prismarine", 1}})};
        }
        path_ = p_.climate() == Climate::dry ? Paving{w_.mix({{"smooth_sandstone", 2}, {"cut_sandstone", 1}}), w_.mix({{"sandstone", 1}}), ""} : gravel_path(w_);
        flags_ = {w_.mix({{"stone_bricks", 2}, {"polished_andesite", 2}, {"andesite", 2}}), w_.mix({{"cobblestone", 1}, {"andesite", 1}}), ""};
        gate_ = W_ / 2;
        garth_ = {38, 38, 60, 60};
    }

    void build() {
        walls();
        church();
        ranges();
        cloister();
        pave_way(p_, {gate_ + 0.0, 12}, {gate_ + 0.0, 20}, 2.4, flags_);
        pave_disc(p_, gate_, 20, 4.5, flags_);
        well(gate_, 20);
        for (const P2& door : doors_) {
            pave_way(p_, door, {gate_ + 0.0, 24}, 1.6, flags_);
        }
        vineyard();
        graveyard();
        orchard();
        kitchen_garden();
        dress();
        plant_rest(p_, 0.3, 0.2, 0.05);
        build_drive(p_, gate_, 2.4, path_);
    }

private:
    std::string roof_stairs(Side up) const { return p_.stairs(s_.roof, up); }
    std::string pane(int n) const { return std::string(n % 2 == 0 ? s_.glass_a : s_.glass_b).append("_stained_glass_pane"); }

    // A steep roof over a block of masonry; it rises two for every one inwards.
    void steep_roof(const Rect2& r, int H, bool ridge_along_u, bool gables) {
        const int span = ridge_along_u ? r.depth() : r.width(), length = ridge_along_u ? r.width() : r.depth();
        const auto put = [&](int along, int over, int h, const auto& what) {
            p_.put(ridge_along_u ? r.u0 + along : r.u0 + over, h, ridge_along_u ? r.v0 + over : r.v0 + along, what);
        };
        for (int over = -1; over <= span; ++over) {
            const int t = std::min(over + 1, span - over), h = H + 2 * t;
            const bool low = over + 1 == t, ridge = over + 1 == span - over;
            const Side up = ridge_along_u ? (low ? Side::back : Side::front) : (low ? Side::right : Side::left);
            for (int along = 0; along < length; ++along) {
                put(along, over, h, ridge ? std::string(s_.roof).append("_slab[type=bottom]") : roof_stairs(up));
                if (t > 0) {
                    put(along, over, h - 1, s_.roof_fill);
                    if (!ridge) {
                        put(along, over, h - 2, s_.roof_fill);
                    }
                }
                if (gables && t > 0 && (along == 0 || along == length - 1)) {
                    for (int k = H + 1; k < h - 1; ++k) {
                        put(along, over, k, s_.wall);
                    }
                }
            }
        }
    }

    void walls() {
        const auto at = [&](int u, int v, bool post) {
            p_.mark(u, v, Cover::built);
            for (int h = 1; h <= (post ? 5 : 4); ++h) {
                p_.put(u, h, v, h < 3 ? s_.base : s_.wall);
            }
            p_.put(u, post ? 6 : 5, v, std::string(s_.trim).append("_slab[type=bottom]"));
        };
        for (int u = 2; u < W_ - 2; ++u) {
            if (std::abs(u - gate_) > 3) {
                at(u, 8, (u - 2) % 8 == 0);
            }
            at(u, D_ - 3, (u - 2) % 8 == 0);
        }
        for (int v = 8; v < D_ - 2; ++v) {
            at(2, v, (v - 8) % 8 == 0);
            at(W_ - 3, v, (v - 8) % 8 == 0);
        }
        // The gatehouse: a room over a passage.
        const Rect2 g{gate_ - 5, 5, gate_ + 5, 11};
        p_.mark(g, Cover::built);
        for (int v = g.v0; v <= g.v1; ++v) {
            for (int u = g.u0; u <= g.u1; ++u) {
                const bool way = std::abs(u - gate_) <= 2, edge = v == g.v0 || v == g.v1 || u == g.u0 || u == g.u1;
                for (int h = 1; h <= 10; ++h) {
                    const bool arch = way && h <= (std::abs(u - gate_) == 2 ? 4 : 5);
                    const bool room = !edge && h >= 7;
                    const bool window = (v == g.v0 || v == g.v1) && h >= 8 && h <= 9 && std::abs(u - gate_) % 3 == 1;
                    p_.put(u, h, v, arch || room ? Mix(air) : window ? Mix(p_.id(pane(u))) : h < 3 ? s_.base : s_.wall);
                }
                if (way) {
                    p_.put(u, 0, v, flags_.middle);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        steep_roof(g, 10, true, true);
        p_.put(gate_, 5, g.mid_v(), "lantern[hanging=true]");
        for (int u = gate_ - 2; u <= gate_ + 2; ++u) {
            pave(p_, {gate_ - 2, 0, gate_ + 2, 4}, path_);
            pave(p_, {gate_ - 2, 12, gate_ + 2, 13}, flags_);
        }
        for (const int k : {-4, 4}) {
            p_.put(gate_ + k, 4, 4, p_.facing("wall_torch", Side::front));
            if (p_.climate() != Climate::dry) {
                plant(p_, gate_ + k * 2, 4, Plant::cypress, rng_);
            }
        }
    }

    // The church lies on the left, its front to the forecourt: tower, nave, transept, choir with a rounded end.
    void church() {
        const int cu = 19, half = 7, H = 12, v0 = 28, cross = 58;
        const int back = std::min(D_ - 9, 76);
        const Rect2 nave{cu - half, v0, cu + half, back - 5}, arms{cu - 14, cross - 6, cu + 14, cross + 6};
        const std::string trim(s_.trim);
        p_.mark(Rect2{nave.u0 - 2, v0 - 6, nave.u1 + 2, back + 1}, Cover::built);
        p_.mark(Rect2{arms.u0 - 1, arms.v0 - 1, arms.u1 + 1, arms.v1 + 1}, Cover::built);
        const auto shell = [&](const Rect2& r) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    const bool edge = u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1;
                    p_.put(u, 0, v, (u + v) % 2 == 0 ? "polished_andesite" : "polished_diorite");
                    for (int h = 1; h <= H; ++h) {
                        p_.put(u, h, v, edge ? (h < 3 ? s_.base : h == H ? Mix(p_.id(s_.pillar)) : s_.wall) : Mix(air));
                    }
                }
            }
        };
        shell(nave);
        steep_roof(nave, H, false, true);
        shell(arms);
        steep_roof(arms, H, true, true);
        // Open the inside where nave and arms cross, up into the roofs.
        for (int v = arms.v0; v <= arms.v1; ++v) {
            for (int u = nave.u0 + 1; u <= nave.u1 - 1; ++u) {
                const int inside = std::min(u - nave.u0, nave.u1 - u), across_v = std::min(v - arms.v0, arms.v1 - v);
                for (int h = 1; h <= H + 2 * std::max(std::min(inside, 7), across_v) - 2; ++h) {
                    if (h <= H || h <= H + 2 * inside - 2) {
                        p_.put(u, h, v, air);
                    }
                }
            }
        }
        for (int v = arms.v0 + 1; v < arms.v1; ++v) {
            for (int u = arms.u0 + 1; u < arms.u1; ++u) {
                for (int h = 1; h <= H; ++h) {
                    p_.put(u, h, v, air);
                }
            }
        }
        // The rounded choir behind.
        for (int v = nave.v1; v <= back; ++v) {
            for (int u = nave.u0; u <= nave.u1; ++u) {
                const double d = std::hypot((u - cu) / 1.0, (v - nave.v1) * 1.25);
                if (d > 7.4) {
                    continue;
                }
                p_.put(u, 0, v, "polished_andesite");
                for (int h = 1; h <= H - 1; ++h) {
                    const bool wall = d > 6.3;
                    const bool window = wall && h >= 4 && h <= 9 && std::abs(u - cu) % 3 == 0 && std::abs(u - cu) < 7;
                    p_.put(u, h, v, window ? Mix(p_.id(std::string(u % 2 == 0 ? s_.glass_a : s_.glass_b).append("_stained_glass"))) : wall ? (h < 3 ? s_.base : s_.wall) : Mix(air));
                }
                for (int h = 0; h <= static_cast<int>((7.6 - d) * 1.2); ++h) {
                    p_.put(u, H + h, v, s_.roof_fill);
                }
            }
        }
        for (int u = cu - 5; u <= cu + 5; ++u) {  // the arch between nave and choir
            for (int h = 1; h <= 10 - std::max(0, std::abs(u - cu) - 3); ++h) {
                p_.put(u, h, nave.v1, air);
            }
        }
        // Buttresses and tall windows between them.
        for (const int side : {-1, 1}) {
            const int wall = side < 0 ? nave.u0 : nave.u1;
            for (int v = v0 + 3; v < nave.v1; v += 5) {
                if (v > arms.v0 - 2 && v < arms.v1 + 2) {
                    continue;
                }
                for (int h = 1; h <= 9; ++h) {
                    p_.put(wall + side, h, v, h < 3 ? s_.base : s_.wall);
                    if (h <= 5) {
                        p_.put(wall + 2 * side, h, v, h == 5 ? Mix(p_.id(p_.stairs(trim, side < 0 ? Side::right : Side::left))) : h < 3 ? s_.base : s_.wall);
                    }
                }
                p_.put(wall + side, 10, v, p_.stairs(trim, side < 0 ? Side::right : Side::left));
                for (const int k : {2, 3}) {
                    if (v + k >= nave.v1 || (v + k >= arms.v0 - 1 && v + k <= arms.v1 + 1)) {
                        continue;
                    }
                    for (int h = 4; h <= 10; ++h) {
                        p_.put(wall, h, v + k, pane(h / 2 + k));
                    }
                    p_.put(wall + side, 3, v + k, trim + "_slab[type=top]");
                    p_.put(wall + side, 11, v + k, p_.stairs(trim, side < 0 ? Side::right : Side::left, true));
                }
            }
            // The arms end in great windows.
            const int end = side < 0 ? arms.u0 : arms.u1;
            for (int k = -4; k <= 4; ++k) {
                for (int h = 4; h <= 16 - std::abs(k); ++h) {
                    if (k % 2 == 0 || h > 12) {
                        p_.put(end, h, cross + k, h == 12 || std::abs(k) == 4 ? Mix(s_.wall) : Mix(p_.id(pane(h + k / 2))));
                    }
                }
            }
        }
        // The tower stands before the nave; its passage is the way in.
        const Rect2 t{cu - 5, v0 - 5, cu + 5, v0 + 5};
        const int top = 32 + rng_.pick(0, 4);
        for (int v = t.v0; v <= t.v1; ++v) {
            for (int u = t.u0; u <= t.u1; ++u) {
                const int a = std::abs(u - cu), b = std::abs(v - v0), ring = std::max(a, b);
                p_.put(u, 0, v, flags_.middle);
                for (int h = 1; h <= top; ++h) {
                    const bool wall = ring >= 4, corner = a >= 4 && b >= 4;
                    const bool way = b >= 4 && a <= 1 && h <= (a == 0 ? 5 : 4);
                    const bool belfry = h >= top - 8 && h <= top - 3 && !corner && ring == 5 && std::min(a, b) <= 2 && std::min(a, b) != 0;
                    const bool open_belfry = h >= top - 8 && h <= top - 3 && ring == 4 && !corner;
                    const bool floor = ring < 4 && (h == 9 || h == top - 9 || h == top);
                    p_.put(u, h, v, way || belfry || open_belfry ? Mix(air) : ring == 5 && corner && a == 5 && b == 5 ? Mix(p_.id(s_.pillar)) : wall ? (h < 3 ? s_.base : h % 9 == 0 ? Mix(p_.id(s_.pillar)) : s_.wall) : floor ? Mix(p_.id("spruce_planks")) : Mix(air));
                }
                if (ring == 5) {
                    p_.put(u, top + 1, v, (a + b) % 2 == 0 ? s_.wall : Mix(p_.id(trim + "_slab[type=bottom]")));
                }
            }
        }
        // The pointed roof.
        const int tip = 18;
        for (int k = 0; k <= tip; ++k) {
            const double reach = 4.4 * (1 - k / (tip + 0.5));
            for (int b = -5; b <= 5; ++b) {
                for (int a = -5; a <= 5; ++a) {
                    if (std::max({std::abs(a) + 0.0, std::abs(b) + 0.0, (std::abs(a) + std::abs(b)) * 0.72}) <= reach) {
                        p_.put(cu + a, top + 1 + k, v0 + b, s_.roof_fill);
                    }
                }
            }
        }
        p_.put(cu, top + tip + 2, v0, "gold_block");
        p_.put(cu, top + tip + 3, v0, "waxed_lightning_rod[facing=up,powered=false]");
        p_.put(cu, top - 5, v0, "bell[attachment=ceiling,facing=north,powered=false]");
        for (int h = top - 4; h < top; ++h) {
            p_.put(cu, h, v0, "spruce_log[axis=y]");
        }
        // A ladder up to the bells, and the round window over the door.
        for (int h = 1; h <= top - 9; ++h) {
            p_.put(cu + 3, h, v0 + 3, p_.facing("ladder", Side::front, "waterlogged=false"));
        }
        for (int h = 11; h <= 17; ++h) {
            for (int a = -3; a <= 3; ++a) {
                const double d = std::hypot(a, h - 14);
                if (d < 3.3) {
                    p_.put(cu + a, h, t.v0, d > 2.4 ? std::string(s_.pillar) : d < 0.6 ? std::string("yellow_stained_glass") : std::string((a + h) % 2 == 0 ? s_.glass_a : s_.glass_b).append("_stained_glass"));
                    p_.put(cu + a, h, t.v0 + 1, d > 2.4 ? s_.wall : Mix(air));
                }
            }
        }
        for (const int k : {-2, 2}) {
            for (int h = 1; h <= 5; ++h) {
                p_.put(cu + k, h, t.v0 - 1, h == 5 ? trim + "_slab[type=bottom]" : std::string(s_.pillar));
            }
            p_.mark(cu + k, t.v0 - 1, Cover::built);
        }
        for (int a = -1; a <= 1; ++a) {
            p_.put(cu + a, 6, t.v0 - 1, trim + "_slab[type=bottom]");
        }
        for (int v = nave.v0; v <= t.v1 + 1; ++v) {  // from the tower into the nave
            for (int a = -1; a <= 1; ++a) {
                p_.put(cu + a, 1, v, air);
                p_.put(cu + a, 2, v, air);
                p_.put(cu + a, 3, v, air);
            }
        }
        doors_.push_back({cu + 0.0, t.v0 - 2.0});
        inside_church(cu, v0 + 6, nave, arms, cross);
        // A side door leads to the cloister.
        const Side to = Side::right;
        for (int h = 1; h <= 3; ++h) {
            p_.put(nave.u1, h, 42, h == 3 ? Mix(p_.id(trim + "_slab[type=top]")) : Mix(air));
            for (int k = 1; k <= 3; ++k) {
                p_.put(nave.u1 + k, h, 42, air);
            }
        }
        p_.door(nave.u1, 1, 42, across(to), "dark_oak");
        for (int u = nave.u1 + 1; u <= nave.u1 + 5; ++u) {
            p_.put(u, 0, 42, flags_.middle);
        }
    }

    void inside_church(int cu, int from, const Rect2& nave, const Rect2& arms, int cross) {
        // Pillars carry arches along the nave; pews stand between them.
        for (int v = from + 2; v < arms.v0; v += 5) {
            for (const int k : {-5, 5}) {
                for (int h = 1; h <= 11; ++h) {
                    p_.put(cu + k, h, v, h == 1 || h == 11 ? std::string(s_.pillar) : std::string("quartz_pillar[axis=y]"));
                }
                for (int d = 1; d <= 2; ++d) {
                    p_.put(cu + k, 11, v + d, p_.stairs(s_.trim, Side::front, true));
                    p_.put(cu + k, 11, v - d, p_.stairs(s_.trim, Side::back, true));
                }
            }
            p_.put(cu, 9, v, "lantern[hanging=true]");
            for (int h = 10; h <= 24 && p_.get(cu, h, v) == air; ++h) {
                p_.put(cu, h, v, "iron_chain[axis=y]");
            }
        }
        for (int v = from + 2; v < arms.v0 - 1; v += 2) {
            for (int k = 2; k <= 4; ++k) {
                p_.put(cu - k, 1, v, p_.stairs("dark_oak", Side::front));
                p_.put(cu + k, 1, v, p_.stairs("dark_oak", Side::front));
            }
        }
        for (int v = from; v < nave.v1; ++v) {
            p_.put(cu, 1, v, v < cross + 5 ? "red_carpet" : "air");
        }
        // The altar on its steps, with candles, and an organ in one arm.
        const int av = nave.v1 + 1;
        for (int u = cu - 4; u <= cu + 4; ++u) {
            for (int v = av - 2; v <= av + 2; ++v) {
                p_.put(u, 1, v, v == av - 2 ? p_.stairs("smooth_quartz", Side::back) : std::string("smooth_quartz"));
            }
        }
        for (int k = -1; k <= 1; ++k) {
            p_.put(cu + k, 2, av + 1, "chiseled_quartz_block");
            p_.put(cu + k, 3, av + 1, k == 0 ? "gold_block" : "white_candle[candles=3,lit=true,waterlogged=false]");
        }
        p_.put(cu - 3, 2, av - 1, p_.facing("lectern", Side::front, "has_book=true,powered=false"));
        for (int k = -4; k <= 4; ++k) {
            const int tall = 4 + (4 - std::abs(k));
            for (int h = 1; h <= tall; ++h) {
                p_.put(arms.u0 + 2, h, cross + k, h < 3 ? "dark_oak_planks" : h % 4 == 3 ? "gold_block" : "quartz_pillar[axis=y]");
            }
        }
        p_.put(arms.u0 + 3, 1, cross, "note_block");
        p_.put(arms.u0 + 5, 1, cross, p_.stairs("dark_oak", Side::right));
        for (int k = -4; k <= 4; k += 2) {  // a rack of candles in the other arm
            p_.put(arms.u1 - 2, 1, cross + k, "stone_brick_wall");
            p_.put(arms.u1 - 2, 2, cross + k, "candle[candles=4,lit=true,waterlogged=false]");
        }
        for (const int u : {arms.u0 + 4, arms.u1 - 4}) {
            p_.put(u, 1, arms.v1 - 1, "stone_bricks");
            p_.put(u, 2, arms.v1 - 1, "lantern[hanging=false]");
            p_.put(u, 1, arms.v0 + 1, "stone_bricks");
            p_.put(u, 2, arms.v0 + 1, "lantern[hanging=false]");
        }
    }

    // Three wings close the cloister: cells in front, library and chapter house at the side, refectory behind.
    void ranges() {
        Skin skin = make_skin(w_, s_.skin);
        skin.wall = s_.wall;  // of one stone with the church
        skin.trim = s_.trim;
        skin.post = s_.pillar;
        const int u0 = garth_.u0 - 4, u1 = garth_.u1 + 4;
        // Cells: a corridor along the cloister side, and seven small rooms.
        const Rect2 cells{u0, garth_.v0 - 13, u1, garth_.v0 - 5};
        build_hall(p_, {.walls = cells, .height = 5, .steep = true, .openings = {{Side::back, 5, 1}, {Side::front, 14, 1}}}, skin);
        const int inner = cells.v1 - 3;
        int n = 0;
        for (int u = cells.u0 + 1; u < cells.u1; ++u) {
            p_.fill(u, 1, inner, u, 5, inner, "white_terracotta");
        }
        for (int a = cells.u0; a + 4 <= cells.u1; a += 4, ++n) {
            if (n > 0) {
                p_.fill(a, 1, cells.v0 + 1, a, 5, inner - 1, "white_terracotta");
            }
            if (a <= cells.u0 + 14 && a + 4 > cells.u0 + 14) {  // the entrance hall
                p_.fill(a + 2, 1, inner, a + 2, 2, inner, Mix(air));
                continue;
            }
            p_.door(a + 2, 1, inner, Side::front, "spruce");
            p_.bed(a + 1, 1, cells.v0 + 2, Side::front, "brown");
            p_.put(a + 3, 1, cells.v0 + 1, p_.facing("lectern", Side::back, "has_book=true,powered=false"));
            p_.put(a + 3, 1, cells.v0 + 3, "chiseled_bookshelf[facing=north,slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=false,slot_5_occupied=false]");
            p_.put(a + 3, 2, cells.v0 + 3, "candle[candles=1,lit=true,waterlogged=false]");
        }
        doors_.push_back({cells.u0 + 14.0, cells.v0 - 2.0});
        // Library over two levels.
        const Rect2 side{garth_.u1 + 5, garth_.v0 - 4, garth_.u1 + 15, garth_.v1 + 4};
        build_hall(p_, {.walls = side, .height = 9, .ridge_along_u = false, .steep = false, .openings = {{Side::left, 8, 2}, {Side::left, 24, 2}, {Side::right, 24, 1}}}, skin);
        const int split = side.v0 + 19;
        p_.fill(side.u0 + 1, 1, split, side.u1 - 1, 9, split, "white_terracotta");
        for (int v = side.v0 + 1; v < split; ++v) {
            for (int u = side.u0 + 1; u < side.u1; ++u) {
                const bool wall = u == side.u0 + 1 || u == side.u1 - 1;
                const bool gallery = u <= side.u0 + 2 || u >= side.u1 - 2 || v >= split - 2;
                const bool door = v >= side.v0 + 6 && v <= side.v0 + 11 && u == side.u0 + 1;
                const bool stair = u == side.u1 - 3;
                if (gallery) {
                    p_.put(u, 5, v, "spruce_planks");
                }
                if (((wall && v % 4 != 0 && !door) || v == side.v0 + 1) && !stair) {
                    for (int h = 1; h <= 8; ++h) {
                        if (h != 5 && (h < 5 || gallery)) {
                            p_.put(u, h, v, h == 4 || h == 8 ? "spruce_planks" : "bookshelf");
                        }
                    }
                }
                if (gallery && (u == side.u0 + 2 || u == side.u1 - 2 || v == split - 2) && !(u == side.u1 - 3)) {
                    const bool rail = (u == side.u0 + 2 || u == side.u1 - 2) ? v < split - 2 : true;
                    if (rail) {
                        p_.put(u, 6, v, "air");
                    }
                }
            }
        }
        for (int i = 0; i < 5; ++i) {  // the stair to the gallery
            const int v = split - 7 + i;
            p_.put(side.u1 - 3, 1 + i, v, p_.stairs("spruce", Side::back));
            for (int h = 1; h <= i; ++h) {
                p_.put(side.u1 - 3, h, v, "spruce_planks");
            }
        }
        for (int v = side.v0 + 4; v < split - 8; v += 5) {
            for (int k = 0; k <= 1; ++k) {
                p_.put(side.mid_u(), 1, v + k, "dark_oak_slab[type=top]");
            }
            p_.put(side.mid_u(), 2, v, "candle[candles=2,lit=true,waterlogged=false]");
            p_.put(side.mid_u() - 1, 1, v, p_.stairs("dark_oak", Side::left));
            p_.put(side.mid_u() + 1, 1, v, p_.stairs("dark_oak", Side::right));
        }
        // The chapter house: seats round the wall and a column in the middle.
        for (int v = split + 1; v < side.v1; ++v) {
            for (int u = side.u0 + 1; u < side.u1; ++u) {
                const bool near_door = u == side.u0 + 1 ? std::abs(v - (side.v0 + 24)) <= 2 : u == side.u1 - 1 && std::abs(v - (side.v0 + 24)) <= 1;
                if ((u == side.u0 + 1 || u == side.u1 - 1) && !near_door) {
                    p_.put(u, 1, v, p_.stairs(s_.trim, u == side.u0 + 1 ? Side::left : Side::right));
                } else if (v == side.v1 - 1 && u > side.u0 + 1 && u < side.u1 - 1) {
                    p_.put(u, 1, v, p_.stairs(s_.trim, Side::back));
                }
            }
        }
        for (int h = 1; h <= 9; ++h) {
            p_.put(side.mid_u(), h, split + 6, "quartz_pillar[axis=y]");
        }
        back_door_ = {side.u1 + 2.0, side.v0 + 24.0};
        // The refectory, with the kitchen at one end.
        const Rect2 hall{u0, garth_.v1 + 5, u1, garth_.v1 + 14};
        build_hall(p_, {.walls = hall, .height = 6, .steep = true, .openings = {{Side::front, 14, 2}, {Side::back, 5, 1}}}, skin);
        const int kitchen = hall.u0 + 9;
        p_.fill(kitchen, 1, hall.v0 + 1, kitchen, 6, hall.v1 - 1, "white_terracotta");
        p_.door(kitchen, 1, hall.v0 + 2, Side::right, "spruce");
        for (int u = kitchen + 2; u < hall.u1 - 1; ++u) {
            for (const int v : {hall.v0 + 4, hall.v1 - 2}) {
                p_.put(u, 1, v, "spruce_slab[type=top]");
                if (u % 4 == 1) {
                    p_.put(u, 2, v, "candle[candles=2,lit=true,waterlogged=false]");
                }
                p_.put(u, 1, v - 1, p_.stairs("spruce", Side::front));
                p_.put(u, 1, v + 1, p_.stairs("spruce", Side::back));
            }
        }
        for (int v = hall.v0 + 1; v < hall.v1 - 1; ++v) {
            p_.put(hall.u0 + 1, 1, v, v % 3 == 0 ? p_.facing("smoker", Side::right, "lit=false") : v % 3 == 1 ? std::string("smooth_stone") : p_.facing("barrel", Side::right, "open=false"));
        }
        for (int v = hall.v0 + 4; v <= hall.v0 + 6; ++v) {
            p_.put(hall.u0 + 5, 1, v, v == hall.v0 + 5 ? "crafting_table" : "spruce_planks");
        }
        for (int h = 1; h <= 17; ++h) {  // the kitchen's chimney
            p_.put(hall.u0 + 2, h, hall.v1 - 1, h == 1 ? "campfire[facing=south,lit=true,signal_fire=false,waterlogged=false]" : h < 4 ? "air" : "bricks");
            p_.put(hall.u0 + 3, h, hall.v1 - 1, h < 4 && h > 1 ? "air" : "bricks");
        }
        kitchen_door_ = {hall.u0 + 5.0, hall.v1 + 2.0};
    }

    // A roofed walk with arches round the garden, joined to every wing.
    void cloister() {
        const Rect2 g = garth_, out{g.u0 - 4, g.v0 - 4, g.u1 + 4, g.v1 + 4};
        const std::string rail = s_.trim == "smooth_sandstone" ? "sandstone_wall" : std::string(s_.trim).append("_wall");
        for (int v = out.v0; v <= out.v1; ++v) {
            for (int u = out.u0; u <= out.u1; ++u) {
                const int deep = std::max({g.u0 - u, u - g.u1, g.v0 - v, v - g.v1});  // 1 to 4 in the walk, 0 or less in the garden
                if (deep < 0) {
                    continue;
                }
                p_.mark(u, v, Cover::built);
                if (deep == 0) {
                    // Pillars every third block, with arches between.
                    const int along = u == g.u0 || u == g.u1 ? v - g.v0 : u - g.u0;
                    const bool gap = along == g.width() / 2, corner = (u == g.u0 || u == g.u1) && (v == g.v0 || v == g.v1);
                    p_.put(u, 0, v, flags_.middle);
                    p_.put(u, 1, v, gap ? "air" : rail);
                    if (corner || (along % 3 == 1 && !gap)) {
                        for (int h = 1; h <= 3; ++h) {
                            p_.put(u, h, v, corner ? std::string(s_.pillar) : rail);
                        }
                    }
                    p_.put(u, 4, v, s_.trim.contains("sandstone") ? "cut_sandstone" : "stone_bricks");
                    continue;
                }
                p_.put(u, 0, v, flags_.middle);
                for (int h = 1; h <= 4; ++h) {
                    if (deep < 4 || p_.get(u, h, v) == air || u < g.u0) {
                        p_.put(u, h, v, air);
                    }
                }
                const Side in = g.u0 - u == deep ? Side::left : u - g.u1 == deep ? Side::right : g.v0 - v == deep ? Side::front : Side::back;
                if (deep < 4) {
                    p_.put(u, 4 + deep / 2, v, deep % 2 == 1 ? std::string(s_.roof).append("_slab[type=top]") : std::string(s_.roof).append("_slab[type=bottom]"));
                } else {
                    p_.put_if_air(u, 5, v, p_.stairs(s_.roof, in));
                }
                if (deep == 2 && (u + v) % 6 == 0) {
                    p_.put(u, 4, v, "lantern[hanging=true]");
                }
            }
        }
        {  // the wall towards the church
            for (int v = out.v0; v <= out.v1; ++v) {
                if (v != 42) {
                    for (int h = 1; h <= 4; ++h) {
                        p_.put(out.u0 - 1, h, v, h < 2 ? s_.base : s_.wall);
                    }
                } else {
                    p_.put(out.u0 - 1, 3, v, s_.wall);
                    p_.put(out.u0 - 1, 4, v, s_.wall);
                    p_.put(out.u0 - 1, 1, v, air);
                    p_.put(out.u0 - 1, 2, v, air);
                    p_.put(out.u0 - 1, 0, v, flags_.middle);
                }
                p_.mark(out.u0 - 1, v, Cover::built);
                p_.put(out.u0 - 1, 5, v, std::string(s_.roof).append("_slab[type=bottom]"));
            }
        }
        // The herb garden: four quarters round a fountain, each with its own plants.
        static constexpr std::array kHerbs{"allium", "azure_bluet", "oxeye_daisy", "cornflower", "blue_orchid", "fern", "lily_of_the_valley", "dandelion"};
        const int cu = g.mid_u(), cv = g.mid_v();
        for (int v = g.v0 + 1; v < g.v1; ++v) {
            for (int u = g.u0 + 1; u < g.u1; ++u) {
                const int a = std::abs(u - cu), b = std::abs(v - cv), edge = std::min({u - g.u0, g.u1 - u, v - g.v0, g.v1 - v});
                p_.mark(u, v, Cover::built);
                if (a <= 1 || b <= 1 || edge == 1 || std::hypot(a, b) < 4.4) {
                    p_.put(u, 0, v, flags_.middle);
                    continue;
                }
                const bool rim = edge == 2 || a == 2 || b == 2 || std::hypot(a, b) < 5.4;
                p_.put(u, 0, v, "grass_block[snowy=false]");
                if (rim) {
                    p_.put(u, 1, v, "azalea_leaves[persistent=true]");
                } else {
                    const int bed = (u < cu ? 0 : 1) + (v < cv ? 0 : 2);
                    p_.put(u, 1, v, kHerbs[static_cast<std::size_t>(bed * 2 + (u + v) / 2 % 2)]);
                }
            }
        }
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                if (std::abs(a) + std::abs(b) == 4) {
                    continue;
                }
                const bool rim = std::max(std::abs(a), std::abs(b)) == 2;
                p_.put(cu + a, 0, cv + b, "stone_bricks");
                p_.put(cu + a, 1, cv + b, rim ? "stone_bricks" : "water[level=0]");
                if (std::abs(a) + std::abs(b) == 3) {
                    p_.put(cu + a, 1, cv + b, "stone_bricks");
                }
            }
        }
        for (int h = 1; h <= 3; ++h) {
            p_.put(cu, h, cv, h == 3 ? "stone_brick_slab[type=bottom]" : "stone_brick_wall");
        }
    }

    void well(int u, int v) {
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                const bool rim = a != 0 || b != 0;
                p_.put(u + a, 1, v + b, rim ? s_.base : Mix(p_.id("water[level=0]")));
                p_.put(u + a, 0, v + b, rim ? s_.base : Mix(p_.id("water[level=0]")));
                p_.put(u + a, 4, v + b, rim ? std::string(s_.roof).append("_slab[type=bottom]") : std::string(s_.roof).append("_slab[type=double]"));
                if (std::abs(a) == 1 && std::abs(b) == 1) {
                    p_.put(u + a, 2, v + b, "spruce_fence");
                    p_.put(u + a, 3, v + b, "spruce_fence");
                }
                p_.mark(u + a, v + b, Cover::built);
            }
        }
        p_.put(u, -1, v, "stone_bricks");
    }

    void vineyard() {
        const Rect2 r{garth_.u1 + 19, 14, W_ - 5, std::min(D_ - 30, 72)};
        if (r.width() < 6) {
            return;
        }
        const Mix earth = w_.mix({{"coarse_dirt", 2}, {"rooted_dirt", 1}, {"packed_mud", 1}});
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                if (p_.cover(u, v) != Cover::free) {
                    continue;
                }
                const int row = (u - r.u0) % 3, along = (v - r.v0) % 20;
                p_.mark(u, v, Cover::path);
                p_.put(u, 0, v, row == 0 ? earth : p_.climate() == Climate::dry ? earth : Mix(p_.id("grass_block[snowy=false]")));
                if (row == 0 && along < 18) {
                    if (along % 5 == 0) {
                        p_.put(u, 1, v, "spruce_fence");
                        p_.put(u, 2, v, "spruce_fence");
                    } else {
                        const double roll = unit_at(p_.seed(), u, 1, v);
                        p_.put(u, 1, v, roll < 0.2 ? "flowering_azalea_leaves[persistent=true]" : "oak_leaves[persistent=true]");
                        if (roll > 0.12) {
                            p_.put(u, 2, v, roll > 0.8 ? "flowering_azalea_leaves[persistent=true]" : "oak_leaves[persistent=true]");
                        }
                    }
                }
            }
        }
        if (r.width() > 14) {
            if (const auto spot = free_spot(p_, 9, 8, {r.mid_u() + 0.0, r.v1 + 8.0}, 1, 14)) {
                press(*spot);
            }
        }
    }

    // The press house, with casks.
    void press(const Rect2& spot) {
        const Rect2 r = spot.inset(1);
        build_hall(p_, {.walls = r, .height = 4, .openings = {{Side::front, r.width() / 2, 1}}, .windows = false}, make_skin(w_, "chalet"));
        for (int v = r.v0 + 2; v < r.v1; ++v) {
            p_.put(r.u0 + 1, 1, v, p_.facing("barrel", Side::right, "open=false"));
            p_.put(r.u0 + 1, 2, v, p_.facing("barrel", Side::right, "open=false"));
        }
        p_.put(r.u1 - 1, 1, r.v1 - 1, "water_cauldron[level=3]");
        doors_.push_back({r.u0 + r.width() / 2 + 0.0, r.v0 - 2.0});
    }

    void graveyard() {
        const Rect2 r{5, std::min(D_ - 9, 76) + 4, 33, D_ - 6};
        pave_way(p_, kitchen_door_, {30, r.v0 + 1.0}, 1.2, path_);
        for (int v = r.v0; v <= r.v1; v += 4) {
            for (int u = r.u0; u <= r.u1 - 1; u += 3) {
                if (!p_.all_free({u, v - 1, u, v + 1}) || rng_.chance(0.15)) {
                    continue;
                }
                const double roll = rng_.unit();
                p_.put(u, 0, v, "podzol[snowy=false]");
                p_.put(u, 0, v - 1, "podzol[snowy=false]");
                if (roll < 0.4) {
                    p_.put(u, 1, v + 1, "stone_brick_wall");
                } else if (roll < 0.7) {
                    p_.put(u, 1, v + 1, p_.stairs("cobblestone", Side::back));
                } else {
                    p_.put(u, 1, v + 1, "polished_andesite");
                    p_.put(u, 2, v + 1, "stone_brick_wall");
                }
                p_.mark(u, v, Cover::planted);
                p_.mark(u, v - 1, Cover::planted);
                p_.mark(u, v + 1, Cover::built);
                if (rng_.chance(0.4)) {
                    p_.put(u, 1, v, rng_.chance(0.5) ? "poppy" : "white_tulip");
                }
            }
        }
    }

    void orchard() {
        for (int v = garth_.v1 + 21; v < D_ - 7; v += 7) {
            for (int u = 38; u < W_ - 8; u += 7) {
                if (p_.all_free({u - 2, v - 2, u + 2, v + 2})) {
                    plant(p_, u, v, p_.climate() == Climate::dry ? Plant::acacia : p_.climate() == Climate::cold ? Plant::birch : (u + v) % 3 == 0 ? Plant::cherry : Plant::oak, rng_);
                }
            }
        }
    }

    // Vegetables, beside the way from the kitchen, close to their water.
    void kitchen_garden() {
        static constexpr std::array kCrops{"carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=7]"};
        for (int i = 0; i < 3; ++i) {
            const auto bed = free_spot(p_, 9, 5, {gate_ + 14.0 + i * 12, 16}, 1, 26);
            if (!bed || bed->v0 < 10) {
                continue;
            }
            for (int v = bed->v0; v <= bed->v1; ++v) {
                for (int u = bed->u0; u <= bed->u1; ++u) {
                    const bool rim = u == bed->u0 || u == bed->u1 || v == bed->v0 || v == bed->v1;
                    if (rim) {
                        p_.put(u, 0, v, "coarse_dirt");
                        p_.put(u, 1, v, "spruce_slab[type=bottom]");
                    } else if (v == bed->mid_v()) {
                        p_.put(u, 0, v, "water[level=0]");
                        p_.put(u, -1, v, "dirt");
                    } else {
                        p_.put(u, 0, v, "farmland[moisture=7]");
                        p_.put(u, 1, v, kCrops[static_cast<std::size_t>((i * 2 + (v > bed->mid_v() ? 1 : 0)) % 4)]);
                    }
                }
            }
            p_.mark(*bed, Cover::built);
        }
        pave_way(p_, back_door_, {W_ - 12.0, back_door_.v}, 1.2, path_);
    }

    void dress() {
        for (int i = 0; i < 8; ++i) {
            const double angle = i * 0.785;
            const int u = gate_ + static_cast<int>(std::lround(std::cos(angle) * 7)), v = 20 + static_cast<int>(std::lround(std::sin(angle) * 6));
            if (p_.cover(u, v) == Cover::free) {
                if (i % 2 == 0) {
                    lamp(p_, u, v, "spruce_fence", 3);
                } else {
                    bench(p_, u, v, v > 20 ? Side::front : Side::back, "spruce");
                }
            }
        }
        for (int v = 13; v < 24; v += 5) {  // tall dark trees line the forecourt
            for (const int u : {6, 11, gate_ - 14, gate_ + 11}) {
                if (p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                    plant(p_, u, v, Plant::cypress, rng_);
                }
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_, gate_ = 0;
    World& w_;
    Stone s_;
    Paving path_, flags_;
    Rect2 garth_{};
    std::vector<P2> doors_;
    P2 back_door_{}, kitchen_door_{};
};

}  // namespace

void build_monastery(World& world, const Atlas& atlas, const Site& site) { Monastery(world, atlas, site).build(); }
