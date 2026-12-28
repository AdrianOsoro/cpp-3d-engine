// A university: old courts round a lawn, a library under a glass lantern, a lecture theatre one can sit down in, and a
// clock tower whose cellar the students have quietly made their own.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

class University {
public:
    University(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "university"), rng_(stream_seed(p_.seed(), "layout")), cu_(p_.width() / 2), cv_(p_.depth() / 2 + 6) {
        const int look = rng_.pick(0, 2);
        old_ = make_skin(world, p_.climate() == Climate::dry ? "sandstone" : look == 0 ? "brick" : "stone");
        if (look == 2 && p_.climate() != Climate::dry) {
            old_.wall = world.mix({{"smooth_sandstone", 4}, {"cut_sandstone", 1}, {"sandstone", 1}});
            old_.trim = "smooth_sandstone";
            old_.post = "chiseled_sandstone";
        }
        old_.wood = "dark_oak";
        new_ = make_skin(world, "modern");
    }

    void build() {
        const Paving stone = stone_path(p_.world());
        pave(p_, {cu_ - 3, 0, cu_ + 3, cv_ - 29}, stone);
        pave(p_, {cu_ - 27, cv_ - 20, cu_ + 27, cv_ + 20}, stone);
        quad();
        front_range();
        side_ranges();
        library();
        theatre();
        science();
        gate_tower();
        green();
        car_park(p_, {cu_ + 10, 2, std::min(cu_ + 56, p_.width() - 4), 17}, 0.7, rng_);
        pave(p_, {cu_ + 4, 7, cu_ + 10, 11}, asphalt(p_.world()));
        plant_rest(p_, 0.10, 0.12, 0.05);
        build_drive(p_, cu_, 3, asphalt(p_.world()));
    }

private:
    void quad() {
        // Striped lawn quarters round a sundial, with a path that everyone cuts across.
        for (int v = cv_ - 15; v <= cv_ + 15; ++v) {
            for (int u = cu_ - 22; u <= cu_ + 22; ++u) {
                const bool cross = std::abs(u - cu_) <= 2 || std::abs(v - cv_) <= 2, middle = std::hypot(u - cu_, v - cv_) < 6;
                if (!cross && !middle) {
                    p_.put(u, 0, v, (u / 3) % 2 == 0 ? "grass_block[snowy=false]" : "moss_block");
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
        ring(p_, cu_, cv_, -1, 2.6, 1, 1, Mix(p_.id("polished_andesite_slab[type=bottom]")));
        p_.put(cu_, 1, cv_, "polished_andesite");
        for (int h = 2; h <= 4; ++h) {
            p_.put(cu_, h, cv_, h == 4 ? "waxed_cut_copper_slab[type=bottom]" : "polished_andesite_wall");
        }
        for (const int a : {-14, 14}) {
            for (const int b : {-9, 9}) {
                plant(p_, cu_ + a, cv_ + b, common_tree(p_.climate(), rng_), rng_);
            }
        }
        for (const int b : {-18, 18}) {
            for (int a = -21; a <= 21; a += 7) {
                if (std::abs(a) > 3) {
                    a % 2 == 0 ? lamp(p_, cu_ + a, cv_ + b, "polished_blackstone_wall", 3) : bench(p_, cu_ + a, cv_ + b, b < 0 ? Side::back : Side::front, "dark_oak");
                }
            }
        }
    }

    static Room teaching(int floor, int index) {
        static constexpr std::array kPlan{Room::classroom, Room::office, Room::lecture, Room::study, Room::classroom, Room::lounge, Room::lab, Room::office, Room::music};
        return kPlan[static_cast<std::size_t>(floor * 4 + index) % kPlan.size()];
    }
    static Room living(int, int index) { return index % 6 == 5 ? Room::lounge : index % 6 == 2 ? Room::kitchen : index % 6 == 4 ? Room::bath : Room::bedroom; }

    void front_range() {
        for (const int side : {-1, 1}) {
            Building b;
            b.walls = side < 0 ? Rect2{cu_ - 44, cv_ - 40, cu_ - 7, cv_ - 22} : Rect2{cu_ + 7, cv_ - 40, cu_ + 44, cv_ - 22};
            b.floors = 3;
            b.storey = 5;
            b.top = Top::mansard;
            b.doors = {{Side::back, 18, 2}, {Side::front, 18, 2}};
            b.rooms = teaching;
            build_storeys(p_, b, old_, rng_);
            pave(p_, {b.walls.u0 + 16, cv_ - 20, b.walls.u0 + 21, cv_ - 19}, stone_path(p_.world()));
        }
    }

    void side_ranges() {
        // On one side of the quad people live, on the other they learn.
        for (const int side : {-1, 1}) {
            Building b;
            b.walls = side < 0 ? Rect2{cu_ - 45, cv_ - 18, cu_ - 29, cv_ + 20} : Rect2{cu_ + 29, cv_ - 18, cu_ + 45, cv_ + 20};
            b.floors = 3;
            b.storey = 5;
            b.top = Top::hip;
            b.doors = {{side < 0 ? Side::right : Side::left, 18, 2}};
            b.rooms = side < 0 ? living : teaching;
            build_storeys(p_, b, old_, rng_);
        }
    }

    // Two floors of books round one tall reading room.
    void library() {
        const Rect2 r{cu_ - 20, cv_ + 23, cu_ + 20, cv_ + 45};
        constexpr int H = 14, kUp = 6;
        Hall hall;
        hall.walls = r;
        hall.height = H;
        hall.cap = Cap::flat;
        hall.openings = {{Side::front, 19, 3}};
        hall.ceiling_lights = false;
        build_hall(p_, hall, old_);
        for (int v = r.v0 + 1; v < r.v1; ++v) {
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                const int in = std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v});
                p_.put(u, 0, v, in <= 5 ? "dark_oak_planks" : (u + v) % 2 == 0 ? "polished_diorite" : "polished_blackstone");
                if (in <= 5) {
                    p_.put(u, kUp, v, "dark_oak_planks");
                    if (in == 5) {
                        p_.put(u, kUp + 1, v, "dark_oak_fence");
                        const int i = (v - r.v0 == 5 || r.v1 - v == 5) ? u - r.u0 : v - r.v0;
                        if (i % 5 == 0) {
                            p_.fill(u, 1, v, u, H - 1, v, "stripped_dark_oak_log[axis=y]");
                        }
                    }
                }
            }
        }
        // Bookcases stand out from the walls, with a lamp in every bay.
        for (const int f : {0, kUp}) {
            for (int u = r.u0 + 3; u <= r.u1 - 3; u += 4) {
                for (const bool back : {false, true}) {
                    if (!back && std::abs(u - cu_) <= 3 && f == 0) {
                        continue;
                    }
                    for (int k = 1; k <= 3; ++k) {
                        const int v = back ? r.v1 - k : r.v0 + k;
                        p_.fill(u, f + 1, v, u, f + 4, v, "bookshelf");
                    }
                    p_.put(u + 1, f + 5, back ? r.v1 - 2 : r.v0 + 2, "lantern[hanging=true]");
                }
            }
            for (int v = r.v0 + 7; v <= r.v1 - 7; v += 4) {
                for (const bool right : {false, true}) {
                    for (int k = 1; k <= 3; ++k) {
                        const int u = right ? r.u1 - k : r.u0 + k;
                        p_.fill(u, f + 1, v, u, f + 4, v, "bookshelf");
                    }
                    p_.put(right ? r.u1 - 2 : r.u0 + 2, f + 5, v + 1, "lantern[hanging=true]");
                }
            }
        }
        // The lanterns of the upper floor need something to hang from.
        for (int v = r.v0 + 1; v < r.v1; ++v) {
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                if (p_.get(u, kUp + 5, v) == p_.id("lantern[hanging=true]")) {
                    p_.fill(u, kUp + 6, v, u, H - 1, v, "iron_chain[axis=y]");
                }
            }
        }
        // Long tables with green lamps.
        for (int v = r.v0 + 8; v <= r.v1 - 8; v += 3) {
            for (int u = r.u0 + 9; u <= r.u1 - 9; ++u) {
                if (std::abs(u - cu_) <= 1) {
                    continue;
                }
                p_.put(u, 1, v, "dark_oak_slab[type=top]");
                if (u % 4 == 0) {
                    p_.put(u, 2, v, "green_candle[candles=2,lit=true,waterlogged=false]");
                } else if (u % 2 == 1) {
                    p_.put(u, 1, v + 1, p_.stairs("dark_oak", Side::back));
                }
            }
        }
        // Stairs on both sides of the door, inside the ring of books.
        for (const int side : {-1, 1}) {
            for (int i = 1; i <= kUp; ++i) {
                const int u = cu_ + side * (3 + i);
                for (int v = r.v0 + 6; v <= r.v0 + 7; ++v) {
                    for (int h = 1; h < i; ++h) {
                        p_.put(u, h, v, "dark_oak_planks");
                    }
                    p_.put(u, i, v, p_.stairs("dark_oak", side < 0 ? Side::left : Side::right));
                    for (int h = i + 1; h <= i + 4; ++h) {
                        p_.put(u, h, v, air);
                    }
                }
            }
            for (int v = r.v0 + 5; v <= r.v0 + 7; ++v) {
                const int u = cu_ + side * (3 + kUp + 1);
                p_.put(u, kUp, v, "dark_oak_planks");
                p_.put(u, kUp + 1, v, air);
                p_.put(u + side, kUp + 1, v, v == r.v0 + 5 ? "air" : "dark_oak_fence");
                p_.put(u + side, kUp, v, "dark_oak_planks");
            }
        }
        // A lantern of glass over the middle.
        for (int v = r.v0 + 7; v <= r.v1 - 7; ++v) {
            for (int u = r.u0 + 8; u <= r.u1 - 8; ++u) {
                const int in = std::min({u - r.u0 - 8, r.u1 - 8 - u, v - r.v0 - 7, r.v1 - 7 - v});
                p_.put(u, H + 1, v, air);
                p_.put(u, H, v, air);
                if (in == 0) {
                    p_.fill(u, H, v, u, H + 1, v, old_.wall);
                    p_.fill(u, H + 2, v, u, H + 3, v, (u + v) % 4 == 0 ? "polished_andesite" : "light_blue_stained_glass");
                    p_.put(u, H + 4, v, old_.trim + "_slab[type=bottom]");
                } else {
                    p_.put(u, H + 3 + std::min(in, 4), v, in % 2 == 0 || u % 4 == 0 ? "light_gray_stained_glass" : "light_blue_stained_glass");
                }
            }
        }
        for (const int a : {-8, 0, 8}) {
            hang_lamp(p_, cu_ + a, H + 7, r.mid_v(), 6);
        }
        p_.put(cu_, 1, r.v1 - 5, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        // The one locked case, which is not locked.
        p_.put(r.u0 + 1, kUp + 1, r.v1 - 1, p_.facing("chest", Side::front, "type=single,waterlogged=false"));
        pave(p_, {cu_ - 3, cv_ + 20, cu_ + 3, r.v0 - 1}, stone_path(p_.world()));
    }

    // Rows that rise away from the speaker, under a shell of a roof.
    void theatre() {
        const Rect2 r{cu_ + 49, cv_ - 16, cu_ + 77, cv_ + 14};
        if (r.u1 > p_.width() - 4) {
            return;
        }
        Hall hall;
        hall.walls = r;
        hall.height = 13;
        hall.cap = Cap::flat;
        hall.windows = false;
        hall.openings = {{Side::front, 13, 3}};
        build_hall(p_, hall, new_);
        const int stage = r.v0 + 9;
        for (int v = stage; v < r.v1; ++v) {
            const int row = v - stage, level = row / 2;
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                const bool aisle = std::abs(u - r.mid_u()) <= 1 || u <= r.u0 + 2 || u >= r.u1 - 2;
                for (int h = 1; h <= level; ++h) {
                    p_.put(u, h, v, h == level && aisle && row % 2 == 0 ? p_.stairs("polished_andesite", Side::back) : std::string("polished_andesite"));
                }
                if (!aisle && row % 2 == 1) {
                    p_.put(u, level + 1, v, p_.stairs("birch", Side::back));
                }
            }
        }
        for (int u = r.u0 + 4; u <= r.u1 - 4; ++u) {
            if (std::abs(u - r.mid_u()) > 3) {
                p_.fill(u, 2, r.v0 + 1, u, 5, r.v0 + 1, "green_terracotta");
            }
        }
        for (int u = r.u0 + 4; u < r.mid_u() - 4; u += 2) {
            p_.put(u, 4, r.v0 + 1, "white_concrete");  // half a proof
            p_.put(u + 1, 3, r.v0 + 1, "white_concrete");
        }
        p_.put(r.mid_u() + 5, 1, r.v0 + 5, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        for (int v = r.v0 + 4; v < r.v1; v += 5) {
            for (int u = r.u0 + 4; u < r.u1; u += 5) {
                p_.put(u, 13, v, "sea_lantern");
            }
        }
        pave(p_, {r.u0 + 10, cv_ - 24, r.u0 + 18, r.v0 - 2}, stone_path(p_.world()));
        pave(p_, {cu_ + 46, cv_ - 24, r.u0 + 18, cv_ - 22}, stone_path(p_.world()));
        pave(p_, {cu_ + 46, cv_ - 45, cu_ + 48, cv_ - 22}, stone_path(p_.world()));
        pave(p_, {cu_ + 4, cv_ - 45, cu_ + 48, cv_ - 43}, stone_path(p_.world()));
    }

    void science() {
        const Rect2 r{cu_ - 78, cv_ - 16, cu_ - 50, cv_ + 14};
        if (r.u0 < 3) {
            return;
        }
        Building b;
        b.walls = r;
        b.floors = 4;
        b.storey = 5;
        b.bay = 5;
        b.wide_windows = true;
        b.doors = {{Side::right, 14, 2}, {Side::front, 13, 2}};
        b.rooms = [](int floor, int index) {
            static constexpr std::array kPlan{Room::lab, Room::lab, Room::office, Room::classroom, Room::workshop, Room::lab, Room::control};
            return kPlan[static_cast<std::size_t>(floor * 3 + index) % kPlan.size()];
        };
        const int roof = build_storeys(p_, b, new_, rng_).roof;
        // Instruments on the roof: a small dome and a mast.
        dome(p_, r.mid_u() - 6, roof + 1, r.mid_v(), 4.5, 4.5, 1.1, Mix(p_.id("white_concrete")));
        for (int h = roof + 1; h <= roof + 9; ++h) {
            p_.put(r.mid_u() + 7, h, r.mid_v(), h % 3 == 0 ? "red_concrete" : "iron_bars");
        }
        pave(p_, {r.u1 + 2, cv_ - 24, cu_ - 47, cv_ + 22}, stone_path(p_.world()));
        pave(p_, {r.u0 + 10, cv_ - 24, r.u1 + 2, r.v0 - 2}, stone_path(p_.world()));
        pave(p_, {cu_ - 48, cv_ - 45, cu_ - 46, cv_ - 22}, stone_path(p_.world()));
        pave(p_, {cu_ - 48, cv_ - 45, cu_ - 4, cv_ - 43}, stone_path(p_.world()));
    }

    // One enters the quad beneath it. A ladder goes up to the clock, and another down.
    void gate_tower() {
        const Rect2 t{cu_ - 6, cv_ - 41, cu_ + 6, cv_ - 21};
        constexpr int kClock = 30;
        p_.mark(t, Cover::built);
        for (int v = t.v0; v <= t.v1; ++v) {
            for (int u = t.u0; u <= t.u1; ++u) {
                const int a = std::abs(u - cu_);
                const bool rim_u = a == 6, rim_v = v == t.v0 || v == t.v1, passage = a <= 2;
                const bool tower = v <= t.v0 + 12;
                const int top = tower ? kClock + 8 : 14;
                for (int h = 0; h <= top; ++h) {
                    const bool rim = rim_u || rim_v || v == t.v0 + 12;
                    const bool arch = passage && h >= 1 && h <= 7 - (a == 2 ? 1 : 0);
                    const bool room = h > 9 && !rim;
                    const bool floor = h == 9 || h == 20 || h == kClock || h == top;
                    if (arch) {
                        p_.put(u, h, v, air);
                    } else if (h == 0) {
                        p_.put(u, h, v, "polished_andesite");
                    } else if (h <= 9 && a > 3 && a < 6 && !rim_v && v > t.v0 + 1 && v < t.v0 + 11) {
                        p_.put(u, h, v, h == 9 ? "dark_oak_planks" : "air");  // porters' rooms beside the way
                    } else if (room) {
                        p_.put(u, h, v, floor ? "dark_oak_planks" : "air");
                    } else {
                        const bool corner = (a >= 5) && (rim_v || v == t.v0 + 12);
                        const bool slit = tower && h > 11 && h < kClock && h % 9 < 5 && h % 9 > 1 && (rim_u ? (v - t.v0) % 4 == 2 : a == 3 || a == 0);
                        p_.put(u, h, v, corner ? Mix(p_.id(old_.post)) : slit ? Mix(p_.id("glass_pane")) : h % 10 == 0 ? Mix(p_.id("polished_andesite")) : old_.wall);
                    }
                }
            }
        }
        // Clocks on all four sides.
        const int mv = t.v0 + 6;
        for (const Side side : all_sides) {
            for (int b = -3; b <= 3; ++b) {
                for (int k = -3; k <= 3; ++k) {
                    if (std::hypot(b, k) > 3.3) {
                        continue;
                    }
                    const int u = dv(side) != 0 ? cu_ + b : side == Side::left ? t.u0 - 1 : t.u1 + 1, v = du(side) != 0 ? mv + b : side == Side::front ? t.v0 - 1 : t.v0 + 13;
                    const bool hand = (b == 0 && k >= 0 && k < 3) || (k == 0 && b >= 0 && b < 2);
                    p_.put(u, kClock + 4 + k, v, hand ? "black_concrete" : std::hypot(b, k) > 2.6 ? "gold_block" : "white_concrete");
                }
            }
        }
        // A pointed roof with four small ones.
        for (int k = 0; k <= 13; ++k) {
            const int in = k / 2;
            for (int v = t.v0 - 1 + in; v <= t.v0 + 13 - in; ++v) {
                for (int u = t.u0 - 1 + in; u <= t.u1 + 1 - in; ++u) {
                    if (k == 0 || std::min({u - t.u0 + 1 - in, t.u1 + 1 - in - u, v - t.v0 + 1 - in, t.v0 + 13 - in - v}) <= 1) {
                        p_.put(u, kClock + 9 + k, v, old_.roof_fill);
                    }
                }
            }
        }
        p_.put(cu_, kClock + 23, mv, "gold_block");
        p_.fill(cu_, kClock + 9 + 13, mv, cu_, kClock + 22, mv, old_.roof_fill);
        // The porter's door, and the ladders.
        const int lu = t.u0 + 1;
        for (int h = 1; h <= 2; ++h) {
            p_.put(cu_ - 3, h, mv, air);
        }
        p_.door(cu_ - 3, 1, mv, Side::left, "dark_oak");
        constexpr int kCellar = -8;
        for (int h = kCellar - 1; h <= 0; ++h) {
            for (int v = t.v0 + 1; v <= t.v0 + 14; ++v) {
                for (int u = t.u0 - 4; u <= t.u1 + 4; ++u) {
                    const bool rim = h == kCellar - 1 || h >= -1 || u == t.u0 - 4 || u == t.u1 + 4 || v == t.v0 + 1 || v == t.v0 + 14;
                    if (h < 0) {
                        p_.put(u, h, v, rim ? Mix(p_.id(h == kCellar - 1 ? "polished_deepslate" : "stone_bricks")) : Mix(air));
                    }
                }
            }
        }
        ladder(p_, lu, mv, kCellar, kClock, Side::left);
        for (int h = kCellar; h <= -1; ++h) {
            p_.put(lu - 1, h, mv, "stone_bricks");
        }
        p_.put(lu, 0, mv, p_.facing("ladder", Side::right));
        p_.put(cu_ + 5, kClock + 1, mv, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        p_.put(cu_, kClock + 7, mv, "bell[attachment=ceiling,facing=north,powered=false]");
        p_.put(cu_, kClock + 8, mv, "dark_oak_planks");
        p_.put(cu_ + 4, kClock + 1, mv + 3, "lantern[hanging=false]");
        p_.put(cu_ + 4, 21, mv + 3, "lantern[hanging=false]");
        p_.put(cu_ + 4, 10, mv + 3, "lantern[hanging=false]");
        p_.put(t.u0 + 2, 8, mv + 2, "lantern[hanging=true]");
        for (const int v : {t.v0 + 3, t.v0 + 16}) {
            p_.put(cu_, 7, v, "lantern[hanging=true]");
        }
        // Down there: a stage, sofas, a bar made of barrels, and a mural nobody signed.
        const int f = kCellar;
        for (int v = t.v0 + 3; v <= t.v0 + 6; ++v) {
            p_.put(cu_ + 8, f, v, "barrel[facing=up,open=false]");
            p_.put(cu_ + 5, f, v, p_.stairs("purpur", Side::left));
        }
        for (int u = cu_ - 5; u <= cu_ + 2; ++u) {
            p_.put(u, f, t.v0 + 12, "red_carpet");
            p_.put(u, f + 1 + ((u + 40) * 7) % 4, t.v0 + 14, rng_.of(std::array<std::string_view, 5>{"magenta_concrete", "yellow_concrete", "cyan_concrete", "orange_concrete", "lime_concrete"}));
        }
        p_.put(cu_ - 4, f, t.v0 + 12, "jukebox[has_record=false]");
        p_.put(cu_ + 1, f, t.v0 + 12, "note_block[instrument=harp,note=0,powered=false]");
        p_.put(cu_ + 7, f, t.v0 + 10, p_.facing("chest", Side::left, "type=single,waterlogged=false"));
        for (const int u : {cu_ - 6, cu_, cu_ + 6}) {
            p_.put(u, -2, t.v0 + 8, "lantern[hanging=true]");
        }
    }

    // Behind, a playing field and a line of bicycles by the way in.
    void green() {
        pave(p_, {cu_ - 46, cv_ + 21, cu_ - 22, cv_ + 23}, gravel_path(p_.world()));
        flag(p_, cu_ - 9, cv_ - 47, 11, rng_.of(std::array<std::string_view, 4>{"blue", "red", "green", "purple"}), "white");
        flag(p_, cu_ + 9, cv_ - 47, 11, "white", rng_.of(std::array<std::string_view, 4>{"blue", "red", "green", "purple"}));
    }

    Plot p_;
    Rng rng_;
    int cu_, cv_;
    Skin old_, new_;
};

}  // namespace
}  // namespace special

void build_university(World& world, const Atlas& atlas, const Site& site) { special::University(world, atlas, site).build(); }
