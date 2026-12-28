#include "aussie/homes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace aussie {

void paling(const Side& s, int u, int h, int v, ::Way edge, int high, std::string_view wood) {
    // An open trapdoor stands on the side opposite to the way it faces.
    const ::Way faces = edge == ::Way::ahead ? ::Way::back : edge == ::Way::back ? ::Way::ahead : edge == ::Way::left ? ::Way::right : ::Way::left;
    for (int k = 0; k < high; ++k) {
        s.put(u, h + k, v, s.facing(std::string(wood) + "_trapdoor", faces, "half=bottom,open=true,powered=false,waterlogged=false"));
    }
}

namespace {

// What a house is made of.
struct Look {
    std::string wall, base, trim;       // wall from the floor up; base below it or its lowest course
    std::string roof, roof_block;       // a name with a slab, and the whole block of the same colour
    std::string gable;                  // fills the triangle under a gable
    std::string post;
    std::string floor;
    std::string door;
    std::string sill;
    bool raised = false;                // on stumps, one step up
    bool gabled = false;                // the roof ends in gables front and back
    bool steep = false;
};

struct Roofing {
    std::string_view slab, block;
};
constexpr std::array kTiles{Roofing{"brick", "bricks"}, Roofing{"granite", "granite"}, Roofing{"red_sandstone", "red_sandstone"}, Roofing{"mud_brick", "mud_bricks"},
                            Roofing{"dark_oak", "dark_oak_planks"}, Roofing{"deepslate_tile", "deepslate_tiles"}, Roofing{"polished_granite", "polished_granite"}};
// Corrugated iron, plain or in the colours sold as Colorbond.
constexpr std::array kIron{Roofing{"smooth_stone", "smooth_stone"}, Roofing{"waxed_oxidized_cut_copper", "waxed_oxidized_cut_copper"}, Roofing{"polished_deepslate", "polished_deepslate"},
                           Roofing{"tuff", "tuff"}, Roofing{"andesite", "andesite"}, Roofing{"nether_brick", "nether_bricks"}, Roofing{"quartz", "quartz_block"}};

Look look_for(Style style, Rng& rng) {
    static constexpr std::array kBricks{"bricks", "mud_bricks", "bricks", "white_terracotta", "polished_granite", "smooth_sandstone"};
    static constexpr std::array kBoards{"pale_oak_planks", "pale_oak_planks", "birch_planks", "light_blue_terracotta", "white_concrete", "warped_planks", "pale_oak_planks"};
    static constexpr std::array kDoors{"dark_oak", "spruce", "mangrove", "warped", "birch", "oak"};
    static constexpr std::array kFloors{"oak_planks", "birch_planks", "spruce_planks", "jungle_planks"};
    const Roofing tile = rng.of(kTiles), iron = rng.of(kIron);
    Look l;
    l.door = rng.of(kDoors);
    l.floor = rng.of(kFloors);
    l.trim = "white_concrete";
    l.post = "pale_oak_fence";
    switch (style) {
        case Style::veneer:
            l.wall = rng.of(kBricks);
            l.base = l.wall;
            l.roof = tile.slab;
            l.roof_block = tile.block;
            l.gable = rng.chance(0.5) ? "white_concrete" : l.wall;
            l.sill = l.wall == "bricks" ? "brick" : "smooth_stone";
            l.post = "iron_bars";
            break;
        case Style::weatherboard:
            l.wall = rng.of(kBoards);
            l.base = "dark_oak_planks";
            l.roof = iron.slab;
            l.roof_block = iron.block;
            l.gable = l.wall;
            l.sill = "pale_oak";
            l.raised = true;
            break;
        case Style::bungalow:
            l.wall = rng.chance(0.5) ? "calcite" : "smooth_sandstone";
            l.base = "bricks";
            l.roof = rng.chance(0.6) ? "brick" : "granite";
            l.roof_block = l.roof == "brick" ? "bricks" : "granite";
            l.gable = "dark_oak_planks";
            l.trim = "dark_oak_planks";
            l.post = "brick_wall";
            l.sill = "dark_oak";
            l.gabled = true;
            break;
        case Style::federation:
            l.wall = "bricks";
            l.base = "stone_bricks";
            l.roof = rng.chance(0.6) ? "granite" : "deepslate_tile";
            l.roof_block = l.roof == "granite" ? "granite" : "deepslate_tiles";
            l.gable = "white_concrete";
            l.sill = "quartz";
            l.raised = true;
            l.steep = true;
            break;
        case Style::townhouse:
            l.wall = rng.chance(0.6) ? "white_concrete" : "light_gray_concrete";
            l.base = "gray_concrete";
            l.trim = "gray_concrete";
            l.roof = "polished_deepslate";
            l.roof_block = "polished_deepslate";
            l.gable = l.wall;
            l.sill = "smooth_stone";
            l.post = "iron_bars";
            break;
    }
    return l;
}

constexpr int kSetback = 7;     // from the footpath to the house
constexpr int kWingOut = 3;     // the front bedroom stands this far before the rest
constexpr int kWing = 6;        // its width, walls included
constexpr int kBodyWidth = 14, kBodyLength = 16;
constexpr int kBodyLeft = 5;    // first wall, past the driveway
constexpr int kLight = 1;

class HomeBuilder {
public:
    HomeBuilder(const Plot& plot, Style style, bool flipped, const Yard& yard, Rng rng)
        : s_(plot, kFrontage, flipped), style_(style), yard_(yard), rng_(rng), l_(look_for(style, rng_)), base_(l_.raised ? 1 : 0) {}

    void build() {
        lawn();
        walls();
        windows();
        roof();
        porch();
        rooms();
        drive();
        fences();
        front_garden();
        back_garden();
    }

private:
    static constexpr int A = kSetback, B = kSetback + kBodyLength - 1, L = kBodyLeft, R = kBodyLeft + kBodyWidth - 1;

    static bool in_body(int u, int v) { return u <= B && v >= L && v <= R && u >= (v < L + kWing ? A : A + kWingOut); }
    static bool is_wall(int u, int v) {
        return in_body(u, v) && !(in_body(u - 1, v) && in_body(u + 1, v) && in_body(u, v - 1) && in_body(u, v + 1) && in_body(u - 1, v + 1));
    }
    int eaves() const { return base_ + 4; }

    void lawn() {
        for (int u = 0; u < kLotDepth; ++u) {
            for (int v = 0; v < kFrontage; ++v) {
                s_.put(u, 0, v, "grass_block[snowy=false]");
            }
        }
    }

    void walls() {
        for (int u = A; u <= B; ++u) {
            for (int v = L; v <= R; ++v) {
                if (!in_body(u, v)) {
                    continue;
                }
                s_.put(u, 0, v, "smooth_stone");
                if (is_wall(u, v)) {
                    if (base_ == 1) {
                        s_.put(u, 1, v, l_.base);
                    }
                    for (int h = 1; h <= 3; ++h) {
                        s_.put(u, base_ + h, v, h == 1 && style_ == Style::bungalow ? l_.base : l_.wall);
                    }
                    s_.put(u, eaves(), v, l_.trim);
                } else {
                    s_.put(u, base_, v, l_.floor);
                    if (base_ == 1) {
                        s_.put(u, 0, v, "dirt");
                    }
                    for (int h = 1; h <= 3; ++h) {
                        s_.put(u, base_ + h, v, air);
                    }
                    s_.put(u, eaves(), v, "white_concrete");
                }
            }
        }
        // Corners stand out in timber houses, as they do under real cover strips.
        if (style_ == Style::weatherboard || style_ == Style::federation) {
            for (const auto& [u, v] : {std::pair{A, L}, {A, L + kWing - 1}, {A + kWingOut, R}, {B, L}, {B, R}}) {
                s_.box(u, base_ + 1, v, u, base_ + 3, v, style_ == Style::federation ? "quartz_bricks" : "white_concrete");
            }
        }
    }

    // Glass set in the wall, a sill below it on the outside, and sometimes a blind above.
    void window(int u, int v, int across, ::Way out, bool blind) {
        const bool along_v = out == ::Way::ahead || out == ::Way::back;
        const int du = out == ::Way::ahead ? 1 : out == ::Way::back ? -1 : 0, dv = out == ::Way::right ? 1 : out == ::Way::left ? -1 : 0;
        for (int i = 0; i < across; ++i) {
            const int wu = u + (along_v ? 0 : i), wv = v + (along_v ? i : 0);
            s_.put(wu, base_ + 2, wv, "glass_pane");
            s_.put(wu, base_ + 3, wv, "glass_pane");
            s_.put(wu + du, base_ + 1, wv + dv, slab(l_.sill, true));
            if (blind) {
                s_.put(wu + du, base_ + 3, wv + dv, s_.facing(style_ == Style::bungalow ? "dark_oak_trapdoor" : "pale_oak_trapdoor", out, "half=top,open=false,powered=false,waterlogged=false"));
            }
        }
    }

    void windows() {
        const bool blinds = rng_.chance(0.45);
        window(A, L + 1, 4, ::Way::back, blinds);
        window(A + kWingOut, L + 9, 4, ::Way::back, blinds);
        window(A + 2, L, 3, ::Way::left, false);
        window(B - 4, L, 3, ::Way::left, false);
        window(A + 5, R, 3, ::Way::right, false);
        window(B - 4, R, 3, ::Way::right, false);
        window(B, L + 1, 3, ::Way::ahead, blinds);
        window(B, R - 3, 3, ::Way::ahead, blinds);
        // Frosted, high and small: the bathroom.
        s_.put(A + 7, base_ + 3, L, "white_stained_glass_pane");
    }

    // How far a column lies inside the roof's edge, counting from 1. Gables carry on past the house, so no hip forms there.
    int inside_roof(int u, int v) const {
        const auto covered = [&](int pu, int pv) {
            if (l_.gabled) {
                return pv >= L - 1 && pv <= R + 1;
            }
            if (style_ != Style::veneer || front_gable_) {
                if (pu < A - 1 && pv >= L - 1 && pv <= L + kWing) {
                    return true;
                }
            }
            for (int du = -1; du <= 1; ++du) {
                for (int dv = -1; dv <= 1; ++dv) {
                    if (in_body(pu + du, pv + dv)) {
                        return true;
                    }
                }
            }
            return false;
        };
        for (int r = 1; r < 12; ++r) {
            for (int i = -r; i <= r; ++i) {
                if (!covered(u + i, v - r) || !covered(u + i, v + r) || !covered(u - r, v + i) || !covered(u + r, v + i)) {
                    return r;
                }
            }
        }
        return 12;
    }

    void roof() {
        front_gable_ = rng_.chance(0.6);
        const int first = A - 1;
        for (int u = first; u <= B + 1; ++u) {
            for (int v = L - 1; v <= R + 1; ++v) {
                bool under = false;
                for (int du = -1; du <= 1; ++du) {
                    for (int dv = -1; dv <= 1; ++dv) {
                        under = under || in_body(u + du, v + dv);
                    }
                }
                if (!under && !l_.gabled) {
                    continue;
                }
                const int k = inside_roof(u, v) - 1;
                // Low roofs rise half a block for each block inwards; steep ones a whole block until near the top.
                int half_steps = k;
                if (l_.steep) {
                    half_steps = k <= 4 ? 2 * k : 8 + (k - 4);
                }
                const int level = eaves() + half_steps / 2;
                const bool whole = half_steps % 2 == 1;
                s_.put(u, level, v, whole ? l_.roof_block : slab(l_.roof));
                if (l_.steep && k > 0 && k <= 4) {
                    s_.put(u, level - 1, v, l_.roof_block);
                }
                // The triangle under a gable is a wall of its own; behind it the roof space stays hollow.
                const bool gable_end = (u == A && in_body(u, v)) || (l_.gabled && ((u == A + kWingOut && in_body(u, v)) || (u == B && in_body(u, v))));
                if (gable_end) {
                    for (int h = eaves(); h < level; ++h) {
                        s_.put(u, h, v, h == eaves() ? l_.trim : l_.gable);
                    }
                    if (whole && k > 3 && k % 2 == 1 && l_.gable != "dark_oak_planks" && (v == L + 2 || v == L + 3)) {
                        s_.put(u, level - 1, v, "spruce_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
                    }
                }
            }
        }
        // A chimney that is swept, a dish or an evaporative cooler.
        if (style_ != Style::townhouse && (style_ != Style::veneer || rng_.chance(0.4))) {
            const int high = style_ == Style::federation ? 11 : 9;
            s_.box(B - 6, base_ + 1, R, B - 6, high, R, "bricks");
            s_.put(B - 6, high + 1, R, "terracotta");
            s_.put(B - 6, high + 2, R, "flower_pot");
        } else {
            const int k = inside_roof(B - 5, L + 6) - 1;
            const int top = eaves() + k / 2 + (k % 2 == 1 ? 1 : 0);
            if (k % 2 == 1) {
                s_.put(B - 5, top, L + 6, "white_concrete");
                s_.put(B - 5, top + 1, L + 6, slab("smooth_stone"));
            }
        }
    }

    // The front door stands back in the corner beside the bedroom, under its own low roof.
    void porch() {
        const int door_v = L + kWing;
        const bool boards = base_ == 1;
        for (int u = A; u < A + kWingOut; ++u) {
            for (int v = L + kWing; v <= R; ++v) {
                s_.put(u, base_, v, boards ? "spruce_planks" : style_ == Style::bungalow ? "terracotta" : "polished_andesite");
                if (boards) {
                    s_.put(u, 0, v, "dirt");
                }
                for (int h = 1; h <= 3; ++h) {
                    if (s_.get(u, base_ + h, v) == air || h == 3) {
                        if (h == 3 && !l_.gabled) {
                            s_.put(u, base_ + 3, v, slab(l_.roof, u == A + 2 || u == A + 1));
                        }
                    }
                }
            }
        }
        if (!l_.gabled) {
            for (int v = L + kWing; v <= R; ++v) {
                s_.put(A - 1, base_ + 3, v, slab(l_.roof));
            }
        }
        for (const int v : {L + 9, R}) {
            if (style_ == Style::bungalow) {
                s_.put(A, base_ + 1, v, "bricks");
                s_.put(A, base_ + 2, v, "bricks");
                s_.put(A, base_ + 3, v, "white_concrete");
            } else {
                s_.put(A, base_ + 1, v, l_.post);
                s_.put(A, base_ + 2, v, l_.post);
                s_.put(A, base_ + 3, v, slab(l_.roof));
            }
        }
        if (style_ == Style::bungalow) {
            for (int v = L + 10; v < R; ++v) {
                s_.put(A, base_ + 1, v, "bricks");
            }
        } else if (boards) {
            // Rail and brackets, white against the shade.
            for (int v = L + 10; v < R; ++v) {
                s_.put(A, base_ + 1, v, "pale_oak_fence");
            }
        }
        s_.door(A + kWingOut, base_ + 1, door_v, l_.door, ::Way::back);
        s_.put(A + kWingOut, base_ + 1, door_v + 1, "glass_pane");
        s_.put(A + kWingOut, base_ + 2, door_v + 1, "glass_pane");
        s_.put(A + 2, base_ + 1, L + 9 + 3, s_.stair("spruce", ::Way::ahead));  // somewhere to sit
        s_.put(A + kWingOut - 1, base_ + 2, door_v + 2, s_.facing("wall_torch", ::Way::back));
        if (boards) {
            for (int v = door_v; v <= door_v + 2; ++v) {
                s_.put(A - 1, 1, v, s_.stair("spruce", ::Way::ahead));
            }
        }
        // The path to the gate.
        for (int u = 0; u < A - (boards ? 1 : 0); ++u) {
            for (int v = door_v; v <= door_v + 1; ++v) {
                s_.put(u, 0, v, style_ == Style::veneer || style_ == Style::townhouse ? "smooth_stone" : "bricks");
            }
        }
    }

    void inner_wall(int u0, int v0, int u1, int v1) { s_.box(u0, base_ + 1, v0, u1, base_ + 3, v1, "white_terracotta"); }
    void lamp(int u, int v) { s_.put(u, eaves(), v, "ochre_froglight[axis=y]"); }

    void bedroom(int u0, int v0, int u1, int v1, bool main) {
        static constexpr std::array kColours{"light_blue", "white", "lime", "pink", "blue", "yellow", "gray", "red"};
        const std::string colour = rng_.of(kColours);
        const int f = base_ + 1;
        for (int u = u0 + 1; u < u1; ++u) {
            for (int v = v0 + 1; v < v1; ++v) {
                s_.put(u, f, v, colour + "_carpet");
            }
        }
        // Pillow at the left wall, or against the outer one.
        s_.bed(u1, f, v0 + 1, colour, ::Way::left);
        if (main) {
            s_.bed(u1 - 1, f, v0 + 1, colour, ::Way::left);
        }
        s_.put(main ? u1 - 2 : u1 - 1, f, v0, slab("birch", true));
        s_.put(main ? u1 - 2 : u1 - 1, f + 1, v0, "potted_azalea_bush");
        s_.box(u0, f, v1, u0, f + 1, v1, "birch_planks");  // built-in wardrobe
        s_.put(u0, f, v0, s_.stair("birch", ::Way::back));
        if (!main) {
            s_.put(u0, f, v0 + 1, slab("birch", true));
        }
        lamp((u0 + u1) / 2, (v0 + v1) / 2);
    }

    void rooms() {
        const int f = base_ + 1;
        const int hall = L + kWing, right = L + 8;
        // Bedroom and bathroom on the left of the hall, a second bedroom on the right, one long room across the back.
        inner_wall(A + 6, L + 1, A + 6, L + 4);
        inner_wall(A + kWingOut + 1, L + 5, A + 8, L + 5);
        inner_wall(A + 9, L + 1, A + 9, R - 1);
        inner_wall(A + kWingOut + 1, right, A + 8, right);
        for (int v = hall; v <= hall + 1; ++v) {
            for (int h = 0; h < 3; ++h) {
                s_.put(A + 9, f + h, v, air);
            }
        }
        s_.door(A + 5, f, L + 5, "birch", ::Way::right);
        s_.door(A + 8, f, L + 5, "birch", ::Way::right);
        s_.door(A + 7, f, right, "birch", ::Way::left);
        bedroom(A + 1, L + 1, A + 5, L + 4, true);
        bedroom(A + kWingOut + 1, right + 1, A + 8, R - 1, false);
        lamp(A + 6, hall);
        s_.put(A + kWingOut + 1, f, hall + 1, slab("oak", true));
        // Bathroom, tiled.
        for (int u = A + 7; u <= A + 8; ++u) {
            for (int v = L + 1; v <= L + 4; ++v) {
                s_.put(u, base_, v, "polished_diorite");
            }
        }
        s_.put(A + 7, f, L + 1, "water_cauldron[level=3]");
        s_.put(A + 7, f, L + 2, "water_cauldron[level=3]");
        s_.put(A + 7, f, L + 4, s_.stair("quartz", ::Way::ahead));
        s_.put(A + 8, f, L + 1, "cauldron");
        lamp(A + 7, L + 3);

        // Kitchen along the left end: bench, sink, stove, fridge, and an island to eat at.
        const int k0 = A + 10, k1 = B - 1;
        for (int u = k0; u <= k1; ++u) {
            s_.put(u, f, L + 1, u == k0 + 1 ? s_.facing("smoker", ::Way::right, "lit=false") : u == k0 + 3 ? std::string("water_cauldron[level=3]") : std::string("smooth_quartz"));
        }
        s_.box(k0, f, L + 2, k0, f + 1, L + 2, "iron_block");
        s_.put(k0 + 1, f + 2, L + 1, "smooth_quartz_slab[type=top,waterlogged=false]");
        for (int u = k0 + 1; u <= k1 - 1; ++u) {
            s_.put(u, f, L + 4, u == k0 + 2 ? "smooth_quartz" : slab("smooth_quartz", true));
        }
        s_.put(k0 + 2, f + 1, L + 4, "potted_lily_of_the_valley");
        // Table for four.
        s_.box(k0 + 1, f, hall + 1, k0 + 2, f, hall + 1, slab("spruce", true));
        s_.put(k0 + 1, f, hall, s_.stair("spruce", ::Way::left));
        s_.put(k0 + 2, f, hall, s_.stair("spruce", ::Way::left));
        s_.put(k0 + 1, f, hall + 2, s_.stair("spruce", ::Way::right));
        s_.put(k0 + 2, f, hall + 2, s_.stair("spruce", ::Way::right));
        // Couch, rug and telly.
        static constexpr std::array kCouch{"gray", "light_gray", "blue", "green", "brown"};
        const std::string rug = rng_.of(kCouch);
        for (int u = k0; u <= k1; ++u) {
            for (int v = R - 3; v <= R - 1; ++v) {
                s_.put(u, f, v, rug + "_carpet");
            }
        }
        s_.put(k0, f, R - 2, "polished_blackstone_slab[type=bottom,waterlogged=false]");
        s_.put(k0, f, R - 3, "polished_blackstone_slab[type=bottom,waterlogged=false]");
        s_.put(k0, f + 1, R - 2, "black_concrete");
        s_.put(k0, f + 1, R - 3, "black_concrete");
        for (int v = R - 3; v <= R - 1; ++v) {
            s_.put(k1, f, v, s_.stair("dark_oak", ::Way::ahead));
        }
        s_.put(k0, f, R - 1, "bookshelf");
        s_.put(k0, f + 1, R - 1, "bookshelf");
        lamp(k0 + 2, L + 3);
        lamp(k0 + 2, R - 2);
        // Glass doors to the garden.
        s_.door(B, f, hall, "pale_oak", ::Way::ahead);
        s_.door(B, f, hall + 1, "pale_oak", ::Way::ahead, true);
        static_cast<void>(kLight);
    }

    void drive() {
        const bool gravel = style_ == Style::weatherboard && rng_.chance(0.5);
        const std::string paving = gravel ? "gravel" : style_ == Style::federation || style_ == Style::bungalow ? "bricks" : "light_gray_concrete";
        const int end = A + 11;
        for (int u = 0; u <= end; ++u) {
            s_.box(u, 0, kDriveFrom, u, 0, kDriveTo, paving);
        }
        // Carport of steel posts, or a garage with its door up.
        const int from = A + 3;
        const bool garage = style_ == Style::veneer || style_ == Style::townhouse ? rng_.chance(0.6) : rng_.chance(0.2);
        for (int u = from; u <= end; ++u) {
            for (int v = 0; v <= L - 1; ++v) {
                s_.put(u, 4, v, slab(l_.roof));
                if (garage && (v == 0 || u == end)) {
                    s_.box(u, 1, v, u, 3, v, l_.wall);
                }
                if (garage && v > 0) {
                    s_.put(u, 0, v, "light_gray_concrete");
                }
            }
        }
        if (garage) {
            s_.box(from, 3, 0, from, 3, L - 1, l_.trim);
            s_.box(end, 1, 0, end, 3, L - 1, l_.wall);
            s_.put(end - 1, 1, 1, "barrel[facing=up,open=false]");
            s_.put(end - 1, 1, 2, "crafting_table");
            s_.put(end - 1, 1, 4, "chest[facing=north,type=single,waterlogged=false]");
            s_.put((from + end) / 2, 4, 2, "ochre_froglight[axis=y]");
        } else {
            for (const int u : {from, end}) {
                for (const int v : {0, L - 1}) {
                    s_.box(u, 1, v, u, 3, v, "iron_bars");
                }
            }
        }
        if (rng_.chance(0.55)) {
            // Nose to the garage: the left side of the car is on the left as one drives in.
            const int left = std::min(s_.v(kDriveFrom), s_.v(kDriveTo));
            parked_car(s_.plot().at(rng_.chance(0.5) ? from + 1 : 1, 0, left), car_colour(rng_));
        }
        // Red for rubbish, yellow for recycling, green for the garden. They wait beside the garage.
        int v = 0;
        for (const std::string_view lid : {"red", "yellow", "lime"}) {
            const int u = from - 1 - v++;
            s_.put(u, 1, 4, "cauldron");
            s_.put(u, 2, 4, std::string(lid) + "_carpet");
        }
    }

    void fences() {
        // Palings from the front of the house to the back fence.
        for (int u = A + kWingOut; u < kLotDepth; ++u) {
            if (s_.get(u, 1, 0) == air) {
                paling(s_, u, 1, 0, ::Way::left);
            }
            if (yard_.fence_right && s_.get(u, 1, kFrontage - 1) == air) {
                paling(s_, u, 1, kFrontage - 1, ::Way::right);
            }
        }
        for (int v = 1; v < kFrontage - 1 && yard_.fence_back; ++v) {
            paling(s_, kLotDepth - 1, 1, v, ::Way::ahead);
        }
        // Between the house and the fence on the far side, with a gate.
        // In front each street shows something else.
        const double what = rng_.unit();
        const std::string front = what < 0.28 ? "pale_oak_fence" : what < 0.5 ? "brick_wall" : what < 0.65 ? "azalea_leaves[persistent=true]" : "";
        for (int v = 0; v < kFrontage && !front.empty(); ++v) {
            const bool gap = (v >= kDriveFrom && v <= kDriveTo) || v == L + kWing || v == L + kWing + 1;
            if (!gap) {
                s_.put(0, 1, v, front);
            }
        }
        s_.put(0, 1, L + kWing + 2, "bricks");
        s_.put(0, 2, L + kWing + 2, slab("smooth_stone"));  // the letterbox
    }

    void front_garden() {
        static constexpr std::array kBeds{"white_tulip", "pink_tulip", "azure_bluet", "allium", "orange_tulip", "fern", "red_tulip"};
        const std::string flower = rng_.of(kBeds);
        // A bed under the windows, stopping at the sill.
        for (int v = L; v < L + kWing - 1; ++v) {
            s_.put(A - 2, 0, v, "podzol[snowy=false]");
            s_.put(A - 2, 1, v, rng_.chance(0.6) ? flower : "fern");
        }
        const Plant shrub = rng_.chance(0.5) ? Plant::bottlebrush : rng_.chance(0.5) ? Plant::street_tree : Plant::wattle;
        if (rng_.chance(0.75)) {
            s_.plant(3, kFrontage - 4, shrub, rng_.bits());
        }
        for (int i = 0; i < 14; ++i) {
            const int u = rng_.pick(1, A - 3), v = rng_.pick(L, kFrontage - 2);
            if (s_.get(u, 1, v) == air && s_.get(u, 0, v) == s_.world().id("grass_block[snowy=false]")) {
                s_.put(u, 1, v, "short_grass");
            }
        }
    }

    void hills_hoist(int u, int v) {
        // The clothesline every backyard has; the washing is out.
        static constexpr std::array kWash{"white", "light_blue", "red", "yellow", "white", "lime"};
        s_.box(u, 1, v, u, 3, v, "iron_bars");
        for (const auto& [du, dv] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            for (int k = 1; k <= 2; ++k) {
                s_.put(u + du * k, 3, v + dv * k, "iron_bars");
            }
            if (rng_.chance(0.8)) {
                s_.put(u + du * 2, 2, v + dv * 2, std::string(rng_.of(kWash)) + "_stained_glass_pane");
            }
        }
    }

    void back_garden() {
        const int from = B + 1, back = kLotDepth - 1, hall = L + kWing;
        // Paving outside the doors, one step down where the house stands on stumps, with a pergola.
        for (int u = from; u <= from + 3; ++u) {
            for (int v = hall - 3; v <= hall + 4; ++v) {
                s_.put(u, 0, v, style_ == Style::veneer ? "smooth_stone" : "bricks");
            }
        }
        if (base_ == 1) {
            s_.box(from, 1, hall - 1, from, 1, hall + 2, "spruce_planks");
            for (int v = hall - 1; v <= hall + 2; ++v) {
                s_.put(from + 1, 1, v, s_.stair("spruce", ::Way::back));
            }
        }
        for (const int v : {hall - 3, hall + 4}) {
            s_.box(from + 3, 1, v, from + 3, 3, v, "spruce_fence");
        }
        for (int v = hall - 3; v <= hall + 4; ++v) {
            for (int u = from; u <= from + 3; ++u) {
                if (u == from + 3 || (v - hall + 3) % 2 == 0 || v == hall + 4) {
                    s_.put(u, 4, v, slab("spruce"));
                }
            }
        }
        // Barbecue against the wall, table on the paving.
        s_.put(from, 1, hall - 3, s_.facing("blast_furnace", ::Way::ahead, "lit=false"));
        s_.put(from + 2, 1, hall + 3, slab("spruce", true));
        s_.put(from + 3, 1, hall + 3, s_.stair("spruce", ::Way::ahead));
        s_.put(from + 2, 1, hall + 2, s_.stair("spruce", ::Way::left));
        // Then the lawn: a shed in one corner, the line, a lemon tree, and room to play.
        const int su = back - 4;
        const std::string iron = rng_.chance(0.5) ? "waxed_oxidized_cut_copper" : "smooth_stone";
        for (int u = su; u <= su + 3; ++u) {
            for (int v = 1; v <= 4; ++v) {
                const bool edge = u == su || u == su + 3 || v == 1 || v == 4;
                s_.put(u, 0, v, "smooth_stone");
                for (int h = 1; h <= 2; ++h) {
                    s_.put(u, h, v, edge ? iron : "air");
                }
                s_.put(u, 3, v, slab(iron));
            }
        }
        s_.door(su, 1, 2, "iron", ::Way::back);
        s_.put(su, 1, 2, air);
        s_.put(su, 2, 2, air);
        s_.put(su + 2, 1, 2, "barrel[facing=up,open=false]");
        s_.put(su + 2, 1, 3, "composter[level=3]");
        s_.plant(back - 3, kFrontage - 3, Plant::lemon_tree, rng_.bits());
        if (yard_.pool) {
            for (int u = from + 5; u <= from + 9; ++u) {
                for (int v = 7; v <= 14; ++v) {
                    const bool edge = u == from + 5 || u == from + 9 || v == 7 || v == 14;
                    s_.put(u, 0, v, edge ? "smooth_sandstone" : "water[level=0]");
                    s_.put(u, -1, v, edge ? "smooth_sandstone" : "water[level=0]");
                    s_.put(u, -2, v, "light_blue_terracotta");
                    if (edge && !(v == 7 && u == from + 6)) {
                        s_.put(u, 1, v, "glass_pane");
                    } else if (edge) {
                        s_.put(u, 1, v, s_.facing("iron_trapdoor", ::Way::left, "half=bottom,open=true,powered=false,waterlogged=false"));
                    }
                }
            }
            s_.put(from + 6, 1, 7, air);  // the way in
        } else {
            hills_hoist(from + 6, 12);
            if (rng_.chance(0.4)) {
                // A trampoline.
                for (int u = from + 5; u <= from + 7; ++u) {
                    for (int v = 6; v <= 8; ++v) {
                        s_.put(u, 1, v, u == from + 6 && v == 7 ? "polished_blackstone_slab[type=top,waterlogged=false]" : "waxed_weathered_cut_copper_slab[type=top,waterlogged=false]");
                    }
                }
            }
        }
        for (int i = 0; i < 20; ++i) {
            const int u = rng_.pick(from + 4, back - 1), v = rng_.pick(5, kFrontage - 2);
            if (s_.get(u, 1, v) == air && s_.get(u, 0, v) == s_.world().id("grass_block[snowy=false]")) {
                s_.put(u, 1, v, "short_grass");
            }
        }
    }

    Side s_;
    Style style_;
    Yard yard_;
    Rng rng_;
    Look l_;
    int base_;
    bool front_gable_ = true;
};

}  // namespace

void build_home(const Plot& plot, Style style, bool flipped, const Yard& yard, Rng rng) { HomeBuilder(plot, style, flipped, yard, rng).build(); }

void build_terraces(const Plot& plot, int count, int depth, Rng rng) {
    // Render in the row's own colour family; every house has its own shade, all share walls.
    static constexpr std::array kFaces{"white_concrete", "smooth_sandstone", "white_terracotta", "calcite", "bricks", "light_gray_concrete"};
    static constexpr std::array kDoors{"dark_oak", "mangrove", "warped", "spruce", "crimson"};
    constexpr int kFront = 4, kDeep = 15, kUp = 5;  // garden, house, and from one floor to the next
    const std::string roof = rng.chance(0.5) ? "smooth_stone" : "polished_deepslate";
    for (int i = 0; i < count; ++i) {
        const Side s(plot.at(0, 0, i * kTerrace), kTerrace, false);
        const std::string face = rng.of(kFaces), lace = "iron_bars";
        const int back = kFront + kDeep - 1, last = kTerrace - 1;
        for (int u = 0; u < depth; ++u) {
            for (int v = 0; v <= last; ++v) {
                s.put(u, 0, v, u < kFront ? "bricks" : "smooth_stone");
            }
        }
        for (int u = kFront; u <= back; ++u) {
            for (int v = 0; v <= last; ++v) {
                const bool side = v == 0 || v == last, end = u == kFront || u == back;
                for (int h = 0; h <= 2 * kUp; ++h) {
                    const bool level = h % kUp == 0;
                    if (side) {
                        s.put(u, h, v, end ? face : "bricks");
                    } else if (end && !level) {
                        s.put(u, h, v, face);
                    } else {
                        s.put(u, h, v, level ? (h == 2 * kUp ? "white_concrete" : "oak_planks") : "air");
                    }
                }
            }
        }
        // The roof falls away behind a parapet with an urn on each party wall.
        for (int u = kFront; u <= back; ++u) {
            const int fall = (u - kFront) / 4;
            for (int v = 0; v <= last; ++v) {
                s.put(u, 2 * kUp + 1, v, u == back && fall > 2 ? slab(roof) : v == 0 || v == last ? std::string("bricks") : slab(roof, fall < 2));
            }
        }
        for (int v = 0; v <= last; ++v) {
            s.put(kFront, 2 * kUp + 1, v, face);
            s.put(kFront, 2 * kUp + 2, v, v == 0 || v == last ? face : v == 3 ? "chiseled_quartz_block" : slab("quartz"));
            s.put(kFront - 1, 2 * kUp + 1, v, s.stair("quartz", ::Way::ahead, "top"));
        }
        s.put(kFront, 2 * kUp + 3, 3, slab("quartz"));
        s.put(kFront, 2 * kUp + 3, 0, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
        s.box(back - 5, 2 * kUp + 1, 0, back - 5, 2 * kUp + 4, 0, "bricks");
        s.put(back - 5, 2 * kUp + 5, 0, "flower_pot");
        // Verandah below, balcony above, both edged with cast-iron lace.
        for (int v = 0; v <= last; ++v) {
            for (int u = kFront - 2; u < kFront; ++u) {
                s.put(u, kUp, v, "spruce_planks");
                s.put(u, 2 * kUp - 1, v, slab(roof, u == kFront - 1));
            }
            s.put(kFront - 2, kUp - 1, v, lace);
            s.put(kFront - 2, kUp + 1, v, lace);
            s.put(kFront - 2, 2 * kUp - 2, v, v == 0 || v == last ? lace : v % 2 == 0 ? "iron_chain[axis=y,waterlogged=false]" : "air");
        }
        for (const int v : {0, last}) {
            for (int h = 1; h < 2 * kUp - 1; ++h) {
                if (h != kUp) {
                    s.put(kFront - 2, h, v, lace);
                }
                s.put(kFront - 1, h == kUp ? kUp : h, v, face);  // the party wall comes forward
            }
        }
        // Door on the left, a tall window beside it, two French windows above.
        s.door(kFront, 1, 1, rng.of(kDoors), ::Way::back);
        s.put(kFront, 3, 1, "yellow_stained_glass_pane");
        for (int h = 1; h <= 3; ++h) {
            s.put(kFront, h, 3, h == 1 ? face : "glass_pane");
            s.put(kFront, h, 4, h == 1 ? face : "glass_pane");
        }
        s.door(kFront, kUp + 1, 2, "pale_oak", ::Way::back);
        s.put(kFront, kUp + 1, 4, "glass_pane");
        s.put(kFront, kUp + 2, 4, "glass_pane");
        for (int h = 2; h <= 3; ++h) {
            for (int v = 2; v <= 4; ++v) {
                s.put(back, kUp + h, v, "glass_pane");
                s.put(back, h, v == 4 ? 4 : v, v == 4 ? "glass_pane" : "glass_pane");
            }
        }
        s.door(back, 1, 1, "spruce", ::Way::ahead);
        // A straight stair along the left wall, from the hall to the landing.
        for (int k = 0; k < kUp; ++k) {
            const int u = kFront + 5 + k;
            s.put(u, k + 1, 1, s.stair("oak", ::Way::ahead));
            for (int below = 1; below <= k; ++below) {
                s.put(u, below, 1, "oak_planks");
            }
            for (int h = k + 2; h <= k + 4; ++h) {
                if (h >= kUp || h < kUp) {
                    s.put(u, h, 1, "air");
                }
            }
        }
        s.box(kFront + 7, kUp + 1, 2, kFront + 9, kUp + 1, 2, "oak_fence");
        // Front room with a fireplace, kitchen at the back, two bedrooms above.
        s.box(kFront + 1, 1, 2, kFront + 3, 1, 4, std::string(rng.chance(0.5) ? "red" : "green") + "_carpet");
        s.put(kFront + 2, 1, last - 1, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
        s.put(kFront + 1, 1, last - 1, "bookshelf");
        s.put(kFront + 3, 1, last - 1, "bookshelf");
        s.put(kFront + 2, 2, last - 1, slab("stone_brick", true));
        s.put(kFront + 4, 1, 3, s.stair("dark_oak", ::Way::ahead));
        s.put(kFront + 4, 1, 4, s.stair("dark_oak", ::Way::ahead));
        for (int u = back - 4; u < back; ++u) {
            s.put(u, 1, last - 1, u == back - 3 ? s.facing("smoker", ::Way::left, "lit=false") : u == back - 2 ? std::string("water_cauldron[level=3]") : std::string("smooth_quartz"));
        }
        s.put(back - 3, 1, 3, slab("spruce", true));
        s.put(back - 4, 1, 3, s.stair("spruce", ::Way::back));
        s.put(back - 2, 1, 3, s.stair("spruce", ::Way::ahead));
        for (const auto& [u, h] : {std::pair{kFront + 3, kUp}, {back - 3, kUp}, {kFront + 3, 2 * kUp}, {back - 3, 2 * kUp}}) {
            s.put(u, h, 3, "ochre_froglight[axis=y]");
        }
        s.bed(kFront + 3, kUp + 1, last - 2, "light_blue", ::Way::right);
        s.bed(back - 2, kUp + 1, last - 2, "white", ::Way::right);
        s.put(kFront + 4, kUp + 1, last - 1, slab("birch", true));
        s.box(back - 4, kUp + 1, last - 1, back - 4, kUp + 2, last - 1, "birch_planks");
        // Iron fence and gate, a pot by the door, a courtyard behind.
        for (int v = 0; v <= last; ++v) {
            if (v != 1) {
                s.put(0, 1, v, lace);
            }
        }
        s.put(2, 1, 5, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
        for (int u = back + 1; u < depth; ++u) {
            for (int h = 1; h <= 2; ++h) {
                s.put(u, h, 0, "bricks");
                if (i == count - 1) {
                    s.put(u, h, last, "bricks");
                }
                if (u == depth - 1) {
                    s.box(u, h, 1, u, h, last - 1, "bricks");
                }
            }
        }
        if (depth - back > 6) {
            s.put(back + 4, 0, 3, "grass_block[snowy=false]");
            s.plant(back + 4, 3, Plant::lemon_tree, rng.bits());
        }
        s.put(back + 1, 1, last - 1, "cauldron");
        s.put(back + 1, 2, last - 1, "red_carpet");
    }
}

}  // namespace aussie
