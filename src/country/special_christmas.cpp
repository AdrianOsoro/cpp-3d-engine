// A small town in the snow where it is always the week before Christmas: a market round a great lit tree, a skating rink,
// a church with a bell to climb to, and a toy maker's workshop with more in the attic than its owner lets on.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr int kSquareV = 47;
constexpr double kSquare = 19;

class ChristmasTown {
public:
    ChristmasTown(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "christmas town"), rng_(stream_seed(p_.seed(), "layout")), cu_(p_.width() / 2), cobble_{world.mix({{"cobblestone", 3}, {"andesite", 3}, {"stone", 2}, {"polished_andesite", 1}}), world.mix({{"stone_bricks", 1}}), "andesite_slab"} {
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 4> kPairs{{{"red", "white"}, {"green", "white"}, {"red", "green"}, {"blue", "white"}}};
        std::tie(first_, second_) = rng_.of(kPairs);
    }

    void build() {
        pave_disc(p_, cu_, kSquareV, kSquare, cobble_);
        pave(p_, {cu_ - 3, 0, cu_ + 3, 30}, cobble_);
        pave(p_, {cu_ - 2, 60, cu_ + 2, 70}, cobble_);
        pave(p_, {cu_ - 21, 21, cu_ + 21, 25}, cobble_);
        gate();
        tree();
        stalls();
        rink();
        church();
        houses();
        workshop();
        stable();
        car_park(p_, {cu_ + 7, 3, cu_ + 43, 18}, 0.7, rng_);
        pave(p_, {cu_ + 4, 7, cu_ + 7, 11}, cobble_);
        lights();
        snowmen();
        plant_rest(p_, 0.35, 0.05, 0.01);
        build_drive(p_, cu_, 2.5, asphalt(p_.world()));
    }

private:
    World& w() { return p_.world(); }
    std::string wool(std::string_view colour) const { return std::string(colour) + "_wool"; }

    // One drives in under the town's name day clock.
    void gate() {
        const Mix stone = w().mix({{"stone_bricks", 6}, {"cracked_stone_bricks", 1}, {"andesite", 2}});
        for (const int u : {cu_ - 5, cu_ + 4}) {
            p_.fill(u, 1, 12, u + 1, 9, 15, stone);
            p_.mark(Rect2{u, 12, u + 1, 15}, Cover::built);
        }
        for (int u = cu_ - 5; u <= cu_ + 5; ++u) {
            const int arch = std::abs(u - cu_) >= 3 ? 6 : 7;
            p_.fill(u, arch, 12, u, 10, 15, stone);
        }
        for (int k = 0; k <= 4; ++k) {
            for (int u = cu_ - 6 + k; u <= cu_ + 6 - k; ++u) {
                p_.put(u, 11 + k, 12, stone);
                p_.put(u, 11 + k, 15, stone);
                for (const int v : {11, 12, 13, 14, 15, 16}) {
                    if (u == cu_ - 6 + k || u == cu_ + 6 - k) {
                        p_.put(u, 11 + k, v, p_.stairs("dark_oak", u < cu_ ? Side::right : Side::left));
                        p_.put(u, 12 + k, v, "white_carpet");
                    }
                }
            }
        }
        for (const int v : {11, 12, 13, 14, 15, 16}) {
            p_.put(cu_, 16, v, "snow_block");
        }
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                p_.put(cu_ + a, 10 + b, 11, a == 0 && b == 0 ? "gold_block" : "white_concrete");
            }
        }
        for (int u = cu_ - 2; u <= cu_ + 2; u += 2) {
            p_.put(u, 6, 13, "lantern[hanging=true]");
        }
        for (const int u : {cu_ - 5, cu_ + 5}) {
            wreath(u, 5, 11);
        }
    }

    void wreath(int u, int h, int v) {
        p_.put(u, h, v, "spruce_leaves[persistent=true]");
        p_.put(u, h - 1, v, "red_wool");
    }

    void tree() {
        const int tall = rng_.pick(27, 33), foot = 4;
        const double wide = rng_.range(6.6, 7.8);
        const Mix needles = w().mix({{"spruce_leaves[persistent=true]", 1}});
        ring(p_, cu_, kSquareV, -1, 4.6, 1, 1, Mix(p_.id("spruce_planks")));
        ring(p_, cu_, kSquareV, 3.6, 4.6, 2, 2, Mix(p_.id("spruce_slab[type=bottom]")));
        ring(p_, cu_, kSquareV, -1, 1.5, 1, tall - 6, Mix(p_.id("spruce_log[axis=y]")));
        static constexpr std::array<std::string_view, 5> kBalls{"red_concrete", "gold_block", "ochre_froglight[axis=y]", "light_blue_concrete", "pearlescent_froglight[axis=y]"};
        const double turns = rng_.range(3.5, 5.0);
        for (int h = foot; h <= tall; ++h) {
            const double t = static_cast<double>(h - foot) / (tall - foot);
            // Boughs in tiers, each a little wider at its foot.
            const double tier = 1 - std::fmod(t * 7, 1.0), radius = wide * (1 - t) * (0.80 + 0.28 * tier) + 0.5;
            for (int b = -9; b <= 9; ++b) {
                for (int a = -9; a <= 9; ++a) {
                    const double d = std::hypot(a, b);
                    if (d > radius) {
                        continue;
                    }
                    p_.put_if_air(cu_ + a, h, kSquareV + b, needles);
                    if (d > radius - 1.0 && tier > 0.75) {
                        p_.put_if_air(cu_ + a, h + 1, kSquareV + b, "white_carpet");
                    }
                    if (d <= radius - 1.1) {
                        continue;
                    }
                    // A string of lights winds up it, and balls hang between the turns.
                    const double wind = std::atan2(b, a) / (2 * std::numbers::pi) + t * turns, part = wind - std::floor(wind);
                    if (part < 0.055 * (1 + 2 * t)) {
                        p_.put(cu_ + a, h, kSquareV + b, "ochre_froglight[axis=y]");
                    } else if (unit_at(p_.seed(), a, h, b) < 0.05) {
                        p_.put(cu_ + a, h, kSquareV + b, kBalls[static_cast<std::size_t>(unit_at(p_.seed(), a, h, b) * 99.9)]);
                    }
                }
            }
        }
        for (const auto& [a, k] : {std::pair{0, 1}, {0, 2}, {0, 3}, {-1, 2}, {1, 2}}) {
            p_.put(cu_ + a, tall + k, kSquareV, k == 2 && a == 0 ? "ochre_froglight[axis=y]" : "gold_block");
        }
        p_.put(cu_, tall + 4, kSquareV, "end_rod[facing=up]");
        // Presents on the stage at its foot.
        for (int i = 0; i < 14; ++i) {
            const double a = rng_.range(0, 6.28);
            const int u = static_cast<int>(std::lround(cu_ + std::cos(a) * 2.6)), v = static_cast<int>(std::lround(kSquareV + std::sin(a) * 2.6));
            static constexpr std::array<std::string_view, 5> kPaper{"red", "lime", "blue", "yellow", "magenta"};
            p_.put_if_air(u, 2, v, wool(rng_.of(kPaper)));
            p_.put_if_air(u, 3, v, std::string(rng_.of(kPaper)) + "_carpet");
        }
        p_.mark(Rect2{cu_ - 5, kSquareV - 5, cu_ + 5, kSquareV + 5}, Cover::built);
    }

    // A wooden hut open towards the tree, with snow on its roof.
    void stall(int u, int v, Side faces, int kind) {
        const auto at = [&](int k, int out) { return std::pair{u + du(faces) * out + (dv(faces) != 0 ? k : 0), v + dv(faces) * out + (du(faces) != 0 ? k : 0)}; };
        const auto put = [&](int k, int out, int h, const auto& what) {
            const auto [pu, pv] = at(k, out);
            p_.put(pu, h, pv, what);
            p_.mark(pu, pv, Cover::built);
        };
        const std::string_view colour = kind % 2 == 0 ? first_ : second_ == "white" ? first_ : second_;
        for (int out = -1; out <= 1; ++out) {
            for (int k = -2; k <= 2; ++k) {
                put(k, out, 0, "spruce_planks");
                const bool corner = std::abs(k) == 2 && out != 0;
                for (int h = 1; h <= 3; ++h) {
                    const bool wall = out == -1 || std::abs(k) == 2;
                    put(k, out, h, corner ? "spruce_log[axis=y]" : wall ? (h == 1 ? "stripped_spruce_wood[axis=y]" : "spruce_planks") : "air");
                }
            }
        }
        for (int k = -1; k <= 1; ++k) {
            put(k, 1, 1, p_.facing("barrel", faces, "open=false"));
        }
        // What it sells.
        static constexpr std::array<std::array<std::string_view, 3>, 6> kGoods{{
            {"cake[bites=0]", "cake[bites=2]", "honeycomb_block"},                                                                     // gingerbread
            {"red_candle[candles=4,lit=true,waterlogged=false]", "white_candle[candles=3,lit=true,waterlogged=false]", "yellow_candle[candles=4,lit=true,waterlogged=false]"},
            {"potted_spruce_sapling", "potted_red_tulip", "moss_block"},
            {"red_wool", "white_wool", "green_wool"},                                                                                 // knitted things
            {"decorated_pot[cracked=false,facing=north,waterlogged=false]", "flower_pot", "potted_white_tulip"},
            {"brown_mushroom_block", "melon", "pumpkin"},
        }};
        for (int k = -1; k <= 1; ++k) {
            put(k, 1, 2, kGoods[static_cast<std::size_t>(kind) % kGoods.size()][static_cast<std::size_t>(k + 1)]);
        }
        put(-1, 0, 1, kind % 6 == 0 ? p_.facing("smoker", faces, "lit=false") : std::string("barrel[facing=up,open=false]"));
        put(0, 0, 3, "lantern[hanging=true]");
        // A pitched roof with its gable to the customers, and a striped awning.
        for (int out = -2; out <= 2; ++out) {
            for (int k = -3; k <= 3; ++k) {
                const int h = 4 + (3 - std::abs(k));
                const Side up = dv(faces) != 0 ? (k < 0 ? Side::right : Side::left) : (k < 0 ? Side::back : Side::front);
                put(k, out, h, p_.stairs("spruce", up));
                if (std::abs(k) <= 2 && std::abs(out) <= 1) {
                    for (int f = 4; f < h; ++f) {
                        put(k, out, f, "spruce_planks");
                    }
                }
                if (k == 0) {
                    put(k, out, h, "snow_block");
                }
            }
        }
        for (int k = -2; k <= 2; ++k) {
            put(k, 2, 4, k % 2 == 0 ? std::string(colour) + "_wool_slab[type=bottom]" : std::string("white_wool_slab[type=bottom]"));
        }
        put(0, 2, 5, "ochre_froglight[axis=y]");
    }

    void stalls() {
        const int shift = rng_.pick(0, 5);
        int i = 0;
        for (const auto& [a, b, faces] : {std::tuple{-13, -9, Side::right}, {-14, 0, Side::right}, {-13, 9, Side::right}, {13, -9, Side::left}, {14, 0, Side::left}, {13, 9, Side::left}, {-6, 14, Side::front}, {6, 14, Side::front}}) {
            stall(cu_ + a, kSquareV + b, faces, shift + i++);
        }
        // Tall tables to stand at with something hot.
        for (const auto& [a, b] : {std::pair{-9, -13}, {-6, -11}, {6, -11}, {9, -13}}) {
            p_.put(cu_ + a, 1, kSquareV + b, "spruce_fence");
            p_.put(cu_ + a, 2, kSquareV + b, "spruce_pressure_plate[powered=false]");
            p_.mark(cu_ + a, kSquareV + b, Cover::built);
        }
        campfire_ring(p_, cu_ - 12, kSquareV - 15, rng_);
    }

    void rink() {
        const double ru = 17, rv = 6.8, mu = cu_ - 25, mv = 11.5;
        for (int v = 3; v <= 20; ++v) {
            for (int u = cu_ - 43; u <= cu_ - 7; ++u) {
                const double d = std::hypot((u - mu) / ru, (v - mv) / rv), out = std::hypot((u - mu) / (ru + 1), (v - mv) / (rv + 1));
                if (d <= 1) {
                    p_.put(u, 0, v, unit_at(p_.seed(), u, 0, v) < 0.25 ? "blue_ice" : "packed_ice");
                    p_.put(u, 1, v, air);
                    p_.mark(u, v, Cover::water);
                } else if (out <= 1.0) {
                    const bool gap = std::abs(v - mv) < 1.6 && u > mu;
                    p_.put(u, 0, v, "smooth_stone");
                    p_.put(u, 1, v, gap ? "air" : (u + v) % 7 == 0 ? "lantern[hanging=false]" : (u + v) % 2 == 0 ? std::string(first_) + "_terracotta" : std::string("white_terracotta"));
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        pave(p_, {cu_ - 7, 10, cu_ - 4, 12}, cobble_);
        bench(p_, cu_ - 8, 16, Side::front, "spruce", 3);
    }

    void church() {
        const Mix stone = w().mix({{"stone_bricks", 6}, {"andesite", 2}, {"cracked_stone_bricks", 1}, {"calcite", 1}});
        Skin skin = make_skin(w(), "stone");
        skin.wall = w().mix({{"white_terracotta", 3}, {"calcite", 3}});
        skin.roof = "dark_oak";
        skin.roof_fill = Mix(p_.id("dark_oak_planks"));
        Hall nave;
        nave.walls = {cu_ - 7, 74, cu_ + 7, 87};
        nave.height = 8;
        nave.ridge_along_u = false;
        nave.steep = true;
        nave.openings = {{Side::front, 6, 3}};
        build_hall(p_, nave, skin);
        // The tower stands before it, and one enters through it.
        const Rect2 t{cu_ - 4, 66, cu_ + 4, 73};
        constexpr int kBells = 25;
        for (int h = 0; h <= kBells + 7; ++h) {
            for (int v = t.v0; v <= t.v1; ++v) {
                for (int u = t.u0; u <= t.u1; ++u) {
                    const bool rim_u = u == t.u0 || u == t.u1, rim_v = v == t.v0 || v == t.v1, corner = rim_u && rim_v;
                    const bool door = rim_v && std::abs(u - cu_) <= 1 && h >= 1 && h <= 4;
                    const bool bells = h > kBells && h < kBells + 6 && !corner && (rim_u ? std::abs(2 * v - t.v0 - t.v1) <= 3 : std::abs(u - cu_) <= 2);
                    const bool slit = (h % 8 == 6 || h % 8 == 5) && (rim_u ? v == t.mid_v() : u == cu_) && h < kBells && !(rim_v && v == t.v1 && h < 14);
                    if (rim_u || rim_v) {
                        p_.put(u, h, v, door ? Mix(air) : bells ? Mix(h == kBells + 1 ? p_.id("stone_brick_wall") : BlockId(air)) : slit ? Mix(p_.id("yellow_stained_glass")) : corner || h % 8 == 0 ? Mix(p_.id("polished_andesite")) : stone);
                    } else {
                        p_.put(u, h, v, h == 0 ? "polished_andesite" : h == kBells || h == kBells + 7 ? "spruce_planks" : h == 13 ? "spruce_planks" : "air");
                    }
                }
            }
        }
        p_.mark(Rect2{t.u0 - 1, t.v0 - 1, t.u1 + 1, t.v1}, Cover::built);
        ladder(p_, t.u0 + 1, t.v0 + 2, 1, kBells, Side::left);
        // Clock faces, a cornice, and the spire with snow on its edges.
        for (const Side side : all_sides) {
            const int u = du(side) != 0 ? (side == Side::left ? t.u0 - 1 : t.u1 + 1) : cu_, v = dv(side) != 0 ? (side == Side::front ? t.v0 - 1 : t.v1 + 1) : t.mid_v();
            for (int k = -1; k <= 1; ++k) {
                for (int h = 20; h <= 22; ++h) {
                    p_.put(u + (dv(side) != 0 ? k : 0), h, v + (du(side) != 0 ? k : 0), h == 21 && k == 0 ? "gold_block" : "white_concrete");
                }
            }
        }
        const int foot = kBells + 8;
        for (int k = 0; k <= 20; ++k) {
            const double half = 5.4 * (1 - k / 20.0);
            for (int v = t.v0 - 2; v <= t.v1 + 2; ++v) {
                for (int u = t.u0 - 2; u <= t.u1 + 2; ++u) {
                    const double a = std::abs(u - cu_), b = std::abs(v - (t.v0 + t.v1) / 2.0), d = std::max({a, b, (a + b) * 0.74});
                    if (d <= half + 0.3 && d > half - 1.6) {
                        p_.put(u, foot + k, v, k == 0 ? Mix(p_.id("polished_andesite")) : unit_at(p_.seed(), u, k, v) < 0.10 ? Mix(p_.id("snow_block")) : w_spire());
                    }
                }
            }
        }
        for (int h = foot + 20; h <= foot + 22; ++h) {
            p_.put(cu_, h, t.mid_v(), "gold_block");
            p_.put(cu_, h, t.mid_v() + 1, "gold_block");
        }
        p_.put(cu_, kBells + 6, t.mid_v(), "spruce_planks");
        p_.put(cu_, kBells + 5, t.mid_v(), "bell[attachment=ceiling,facing=north,powered=false]");
        p_.put(cu_ + 2, kBells + 1, t.v1 - 2, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        p_.put(cu_ + 2, kBells + 1, t.v0 + 1, "lantern[hanging=false]");
        p_.put(cu_ + 2, 1, t.v0 + 1, "lantern[hanging=false]");
        // Pews, candles, and a crib in the straw.
        for (int v = 76; v <= 82; v += 2) {
            for (int u = cu_ - 5; u <= cu_ + 5; ++u) {
                if (std::abs(u - cu_) > 1) {
                    p_.put(u, 1, v, p_.stairs("dark_oak", Side::front));
                }
            }
        }
        for (int v = 74; v <= 84; ++v) {
            p_.put(cu_, 1, v, "red_carpet");
        }
        for (int u = cu_ - 2; u <= cu_ + 2; ++u) {
            p_.put(u, 1, 86, std::abs(u) % 2 == 0 ? "hay_block[axis=y]" : "polished_andesite");
            p_.put(u, 2, 86, u == cu_ ? "barrel[facing=up,open=false]" : "white_candle[candles=3,lit=true,waterlogged=false]");
        }
        for (int h = 4; h <= 8; ++h) {
            for (int u = cu_ - 1; u <= cu_ + 1; ++u) {
                static constexpr std::array<std::string_view, 3> kGlass{"red_stained_glass", "yellow_stained_glass", "blue_stained_glass"};
                p_.put(u, h, 87, kGlass[static_cast<std::size_t>((h + std::abs(u - cu_)) % 3)]);
            }
        }
    }

    Mix w_spire() const { return Mix(p_.id("waxed_oxidized_cut_copper")); }

    void houses() {
        static constexpr std::array<std::string_view, 4> kWalls{"white", "chalet", "brick", "dark"};
        const int shift = rng_.pick(0, 3);
        int i = 0;
        const auto house = [&](const Rect2& lot, Side front) {
            Style style = lodge_style(w(), "chalet", 2, 3);
            const Skin skin = make_skin(w(), kWalls[static_cast<std::size_t>(i + shift) % 4]);
            style.materials.wall = skin.wall;
            style.materials.roof = i % 3 == 1 ? w().mix({{"snow_block", 1}}) : style.materials.roof;
            style.pitch = Pitch::steep;
            style.balconies = 0.3;
            build_lodge(p_, lot, front, style, rng_);
            ++i;
            // Swept steps, and a small tree by the door.
            const int u = front == Side::right ? lot.u1 + 2 : front == Side::left ? lot.u0 - 2 : lot.u0, v = front == Side::front ? lot.v0 - 2 : lot.v0 + 1;
            if (p_.cover(u, v) == Cover::free) {
                p_.put(u, 1, v, "spruce_fence");
                p_.put(u, 2, v, "spruce_leaves[persistent=true]");
                p_.put(u, 3, v, "spruce_leaves[persistent=true]");
                p_.put(u, 4, v, "lantern[hanging=false]");
                p_.mark(u, v, Cover::built);
            }
        };
        for (const int v : {28, 42, 56}) {
            const int d = rng_.pick(10, 12);
            house({cu_ - 35, v, cu_ - 23, v + d}, Side::right);
            house({cu_ + 23, v, cu_ + 35, v + rng_.pick(10, 12)}, Side::left);
        }
        house({cu_ - 24, 74, cu_ - 12, 86}, Side::front);
        house({cu_ + 12, 74, cu_ + 22, 86}, Side::front);
        // Lanes past the doors.
        pave(p_, {cu_ - 21, 26, cu_ - 19, 71}, cobble_);
        pave(p_, {cu_ + 19, 26, cu_ + 21, 71}, cobble_);
        pave(p_, {cu_ - 40, 69, cu_ + 40, 71}, cobble_);
    }

    void workshop() {
        const Rect2 r{cu_ + 27, 74, cu_ + 42, 86};
        Hall hall;
        hall.walls = r;
        hall.height = 5;
        hall.steep = true;
        hall.openings = {{Side::front, 7, 2}};
        build_hall(p_, hall, make_skin(w(), "barn"));
        // An attic under the roof, reached by a ladder behind the shelves.
        for (int v = r.v0 + 1; v < r.v1; ++v) {
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                p_.put(u, 5, v, "spruce_planks");
            }
        }
        for (int v = r.v0 + 3; v <= r.v1 - 3; ++v) {
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                for (int h = 6; h <= 8; ++h) {
                    p_.put(u, h, v, air);
                }
            }
        }
        ladder(p_, r.u1 - 1, r.v1 - 4, 1, 5, Side::right);
        p_.fill(r.u1 - 2, 1, r.v1 - 2, r.u1 - 2, 3, r.v1 - 1, "bookshelf");
        // Work benches, shelves of toys.
        for (int u = r.u0 + 2; u <= r.u0 + 9; ++u) {
            p_.put(u, 1, r.v0 + 6, u % 4 == 2 ? "crafting_table" : "spruce_slab[type=top]");
            static constexpr std::array<std::string_view, 6> kToys{"red_wool", "note_block[instrument=harp,note=0,powered=false]", "yellow_candle[candles=1,lit=true,waterlogged=false]", "lime_carpet", "jukebox[has_record=false]", "blue_carpet"};
            p_.put(u, 2, r.v0 + 6, rng_.of(kToys));
        }
        for (int u = r.u0 + 2; u <= r.u1 - 4; ++u) {
            for (int h = 1; h <= 3; ++h) {
                static constexpr std::array<std::string_view, 7> kShelf{"red_wool", "lime_wool", "bookshelf", "barrel[facing=up,open=false]", "yellow_wool", "light_blue_wool", "bookshelf"};
                p_.put(u, h, r.v1 - 1, rng_.of(kShelf));
            }
        }
        p_.put(r.u0 + 1, 1, r.v0 + 2, p_.facing("furnace", Side::right, "lit=true"));
        for (const int u : {r.u0 + 4, r.u0 + 10}) {
            p_.put(u, 4, r.v0 + 4, "lantern[hanging=true]");
        }
        // The attic: a bed, a red coat's worth of wool, and the list.
        p_.bed(r.u0 + 2, 6, r.v0 + 5, Side::left, "red");
        p_.put(r.u0 + 1, 6, r.v0 + 7, p_.facing("chest", Side::right, "type=single,waterlogged=false"));
        p_.put(r.u0 + 4, 6, r.v0 + 8, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        for (int i = 0; i < 16; ++i) {
            static constexpr std::array<std::string_view, 5> kPaper{"red", "lime", "blue", "yellow", "white"};
            const int u = rng_.pick(r.u0 + 6, r.u1 - 4), v = rng_.pick(0, 1) == 0 ? r.v0 + 4 : r.v1 - 4;
            p_.put(u, 6, v, wool(rng_.of(kPaper)));
        }
        p_.put(r.u0 + 7, 8, r.mid_v(), "lantern[hanging=true]");
        p_.put(r.u0 + 7, 9, r.mid_v(), "spruce_planks");
    }

    // Behind it, a sleigh far too large for the pony in the next field, and hay for eight.
    void stable() {
        const Rect2 r{cu_ - 43, 74, cu_ - 29, 86};
        Hall hall;
        hall.walls = r;
        hall.height = 5;
        hall.windows = false;
        hall.openings = {{Side::front, 4, 6}};
        build_hall(p_, hall, make_skin(w(), "chalet"));
        for (int u = r.u0 + 1; u < r.u1; ++u) {
            for (int v = r.v0 + 1; v < r.v1; ++v) {
                p_.put(u, 0, v, unit_at(p_.seed(), u, 9, v) < 0.5 ? "podzol[snowy=false]" : "coarse_dirt");
            }
            p_.put(u, 1, r.v1 - 1, u % 2 == 0 ? "hay_block[axis=y]" : "water_cauldron[level=3]");
        }
        const int su = r.mid_u(), sv = r.v0 + 3;
        for (int k = 0; k < 7; ++k) {
            for (int a = -1; a <= 1; ++a) {
                p_.put(su + a, 1, sv + k, a == 0 ? "air" : "gold_block");
                p_.put(su + a, 2, sv + k, "red_concrete");
                if (std::abs(a) == 1 || k == 6) {
                    p_.put(su + a, 3, sv + k, k == 0 ? p_.stairs("mangrove", Side::back) : std::string("red_concrete"));
                }
            }
        }
        for (const int k : {3, 4, 5}) {
            p_.put(su, 3, sv + k, k == 4 ? "yellow_wool" : "lime_wool");
        }
        p_.put(su, 3, sv + 1, p_.stairs("dark_oak", Side::back));
        pave(p_, {cu_ - 40, 72, cu_ - 32, 73}, cobble_);
    }

    // Strings of lanterns across the way in and round the square.
    void lights() {
        const std::string chain = p_.axis("iron_chain", true);
        for (int v = 19; v <= 31; v += 6) {
            const int half = v > 26 ? 6 : 5;
            for (const int u : {cu_ - half, cu_ + half}) {
                for (int h = 1; h <= 6; ++h) {
                    p_.put(u, h, v, "spruce_fence");
                }
                p_.mark(u, v, Cover::built);
            }
            for (int u = cu_ - half + 1; u < cu_ + half; ++u) {
                p_.put(u, 6, v, chain);
                if ((u - cu_) % 2 == 0) {
                    p_.put(u, 5, v, "lantern[hanging=true]");
                }
            }
        }
        for (int i = 0; i < 12; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 6;
            const int u = static_cast<int>(std::lround(cu_ + std::cos(a) * 18)), v = static_cast<int>(std::lround(kSquareV + std::sin(a) * 18));
            if (p_.cover(u, v) == Cover::path && std::abs(u - cu_) > 3) {
                lamp(p_, u, v, "spruce_fence", 4);
                p_.put(u, 3, v, "spruce_fence");
            }
        }
    }

    void snowmen() {
        int left = 4;
        for (int i = 0; i < 60 && left > 0; ++i) {
            const int u = rng_.pick(6, p_.width() - 7), v = rng_.pick(22, p_.depth() - 7);
            const Rect2 spot{u - 1, v - 1, u + 1, v + 1};
            if (!p_.all_free(spot)) {
                continue;
            }
            --left;
            p_.put(u, 1, v, "snow_block");
            p_.put(u, 2, v, "snow_block");
            p_.put(u, 3, v, p_.facing("carved_pumpkin", Side::front));
            p_.put(u, 4, v, "black_carpet");
            p_.mark(spot, Cover::built);
        }
    }

    Plot p_;
    Rng rng_;
    int cu_;
    Paving cobble_;
    std::string_view first_, second_;
};

}  // namespace
}  // namespace special

void build_christmas_town(World& world, const Atlas& atlas, const Site& site) { special::ChristmasTown(world, atlas, site).build(); }
