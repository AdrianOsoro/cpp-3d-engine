// A theme park: a car park and gate at the road, a street of shops, a round square with a carousel, a castle behind it,
// and the rides round the edges. The plan has a wide and a deep form, so it fits however the site lies.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"
#include "country/leisure_rides.hpp"

namespace {

using namespace leisure;

class ThemePark {
public:
    ThemePark(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "theme park"), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), mid_(p_.width() / 2) {
        static constexpr std::array kSchemes{Colours{"red", "yellow", "light_blue"}, Colours{"blue", "orange", "white"}, Colours{"purple", "pink", "yellow"}, Colours{"cyan", "red", "yellow"}};
        c_ = kSchemes[static_cast<std::size_t>(rng_.pick(0, 3))];
        walk_ = {world.mix({{"smooth_sandstone", 3}, {"cut_sandstone", 1}, {"smooth_stone", 1}}), world.mix({{"polished_andesite", 1}}), "smooth_sandstone_slab"};
        square_ = {world.mix({{"polished_granite", 2}, {"smooth_sandstone", 3}}), world.mix({{"polished_andesite", 1}}), ""};
    }

    void build() {
        lawns();
        front();
        gate();
        street();
        hub();
        castle(mid_, hub_v_ + 20);
        lake();
        rides();
        for (const P2& door : doors_) {
            pave_way(p_, door, {mid_ + (door.u < mid_ ? -10.0 : 10.0), hub_v_ + 0.0}, 2.6, walk_);
        }
        queues();
        dress();
        plant_rest(p_, 0.42, 0.12, 0.05);
        build_drive(p_, mid_, 3.4, asphalt(p_.world()));
    }

private:
    static constexpr int kGate = 25;

    // Watered grass everywhere, whatever the climate, except in the snow.
    void lawns() {
        if (p_.climate() != Climate::dry) {
            return;
        }
        const Mix grass = p_.world().mix({{"grass_block[snowy=false]", 8}, {"moss_block", 1}});
        for (int v = kGate; v < D_ - 3; ++v) {
            for (int u = 3; u < W_ - 3; ++u) {
                p_.put(u, 0, v, grass);
                p_.put(u, -1, v, "dirt");
            }
        }
    }

    void front() {
        const Paving road = asphalt(p_.world());
        pave(p_, {mid_ - 4, 0, mid_ + 4, kGate - 6}, road);
        for (const int side : {-1, 1}) {
            const int from = side < 0 ? 4 : mid_ + 5, to = side < 0 ? mid_ - 5 : W_ - 5;
            car_park(p_, {from, 2, to, 18}, 0.7, rng_);
        }
        vehicle(p_, mid_ - 12, kGate - 5, Side::left, Vehicle::bus, c_.second);
        pave(p_, {4, 19, W_ - 5, kGate}, {p_.world().mix({{"smooth_stone", 3}, {"light_gray_concrete", 1}}), p_.world().mix({{"smooth_stone", 1}}), ""});
        for (int u = 8; u < W_ - 8; u += 12) {
            if (std::abs(u - mid_) > 8 && p_.cover(u, 20) == Cover::path) {
                lamp(p_, u, 20, "iron_bars", 4);
            }
        }
        // The fence all round.
        for (int u = 3; u < W_ - 3; ++u) {
            for (const int v : {kGate, D_ - 3}) {
                fence_piece(u, v, u % 6 == 0);
            }
        }
        for (int v = kGate; v < D_ - 2; ++v) {
            for (const int u : {3, W_ - 4}) {
                fence_piece(u, v, v % 6 == 0);
            }
        }
    }

    void fence_piece(int u, int v, bool post) {
        p_.put(u, 1, v, post ? "stone_bricks" : "iron_bars");
        p_.put(u, 2, v, post ? "stone_bricks" : "iron_bars");
        p_.put(u, 3, v, post ? "stone_brick_slab[type=bottom]" : "air");
        p_.mark(u, v, Cover::built);
    }

    // Three arches between two towers, with ticket booths on either side.
    void gate() {
        const Mix wall = p_.world().mix({{"white_terracotta", 3}, {"smooth_quartz", 1}});
        const Mix first(p_.id(c_.of(c_.first, "concrete"))), second(p_.id(c_.of(c_.second, "concrete")));
        for (int u = mid_ - 11; u <= mid_ + 11; ++u) {
            const int a = std::abs(u - mid_), arch = a % 7 == 3 || a % 7 == 4 ? 0 : a <= 2 ? 6 - (a == 2) : 5 - (a == 5 || a == 9);
            for (int v = kGate - 1; v <= kGate + 1; ++v) {
                for (int h = 1; h <= 10; ++h) {
                    if (h > arch) {
                        p_.put(u, h, v, h == 10 ? second : h == 7 ? first : wall);
                    } else {
                        p_.put(u, h, v, air);
                    }
                }
                p_.put(u, 11, v, (u % 2 == 0) ? "smooth_quartz_slab[type=bottom]" : "smooth_quartz");
                p_.mark(u, v, arch > 0 ? Cover::path : Cover::built);
                p_.put(u, 0, v, "smooth_stone");
            }
            if (arch > 0) {
                p_.put(u, arch, kGate - 1, a % 2 == 0 ? "lantern[hanging=true]" : "air");
                if (a == 2 || a == 5 || a == 9) {
                    p_.put(u, 1, kGate, p_.facing("birch_fence_gate", Side::front, "in_wall=false,open=true,powered=false"));
                } else if (a == 1 || a == 6 || a == 8) {
                    p_.put(u, 1, kGate, "iron_bars");
                }
            }
        }
        for (const int side : {-1, 1}) {
            const int u = mid_ + side * 14;
            round_tower(p_, u, kGate, 3.4, 1, 15, wall);
            for (int h = 5; h <= 15; h += 5) {
                ring(u, kGate, 3.4, h, h == 15 ? second : first);
            }
            spire(p_, u, kGate, 4.4, 16, 11, first, Mix(p_.id("white_concrete")));
            p_.put(u, 28, kGate, "gold_block");
            for (int h = 1; h <= 2; ++h) {  // a ticket window in each tower
                p_.put(u, h, kGate - 3, h == 1 ? p_.facing("barrel", Side::front, "open=false") : std::string("light_blue_stained_glass"));
            }
            for (const int k : {0, 1}) {
                kiosk(p_, mid_ + side * (22 + 8 * k), kGate - 3, Side::front, c_.first, "white", rng_);
            }
        }
        // Flags on the wall.
        for (int u = mid_ - 9; u <= mid_ + 9; u += 6) {
            for (int h = 12; h <= 15; ++h) {
                p_.put(u, h, kGate, "iron_bars");
            }
            for (int k = 1; k <= 2; ++k) {
                p_.put(u + k, 15, kGate, c_.of(u % 12 == 0 ? c_.first : c_.second, "wool"));
                p_.put(u + k, 14, kGate, c_.of(c_.third, "wool"));
            }
        }
    }
    void ring(int u, int v, double radius, int h, const Mix& what) {
        for (int b = -5; b <= 5; ++b) {
            for (int a = -5; a <= 5; ++a) {
                const double d = std::hypot(a, b);
                if (d <= radius + 1.1 && d > radius - 0.8) {
                    p_.put(u + a, h, v + b, what);
                }
            }
        }
    }

    // Small shops with coloured fronts and striped awnings.
    void street() {
        hub_v_ = kGate + 41;
        pave(p_, {mid_ - 6, kGate + 2, mid_ + 6, hub_v_ - 10}, walk_);
        static constexpr std::array kFronts{"pink_terracotta", "light_blue_terracotta", "yellow_terracotta", "lime_terracotta", "white_terracotta", "orange_terracotta", "magenta_terracotta", "cyan_terracotta"};
        const int start = rng_.pick(0, 7);
        for (int i = 0; i < 6; ++i) {
            const bool left = i % 2 == 0;
            const int v0 = kGate + 3 + (i / 2) * 9;
            const Rect2 r = left ? Rect2{mid_ - 16, v0, mid_ - 8, v0 + 7} : Rect2{mid_ + 8, v0, mid_ + 16, v0 + 7};
            Skin skin = make_skin(p_.world(), i % 3 == 0 ? "white" : i % 3 == 1 ? "brick" : "stone");
            skin.wall = Mix(p_.id(kFronts[static_cast<std::size_t>(start + i * 3) % 8]));
            skin.trim = "smooth_quartz";
            skin.post = "smooth_quartz";
            const Side out = left ? Side::right : Side::left;
            const int tall = 6 + (i * 5 + start) % 3;
            build_hall(p_, {.walls = r, .height = tall, .cap = i % 3 == 1 ? Cap::flat : Cap::gable, .ridge_along_u = i % 2 == (start & 1), .openings = {{out, 3, 2}}, .bay = 4}, skin);
            // The awning, over the pilasters.
            const int au = left ? r.u1 : r.u0;
            for (int v = r.v0; v <= r.v1; ++v) {
                const std::string cloth = c_.of(v % 2 == 0 ? c_.first : std::string_view("white"), "wool");
                p_.put(au + du(out), 4, v, cloth);
                p_.put(au + 2 * du(out), 4, v, cloth + "_slab[type=bottom]");
            }
            // Goods inside, seen through the windows.
            const int back = left ? r.u0 + 1 : r.u1 - 1;
            static constexpr std::array kGoods{"red_wool", "yellow_wool", "bookshelf", "melon", "pumpkin", "cake[bites=0]", "white_wool", "light_blue_wool", "honeycomb_block"};
            for (int v = r.v0 + 1; v < r.v1; ++v) {
                p_.put(back, 1, v, p_.facing("barrel", out, "open=false"));
                p_.put(back, 2, v, kGoods[static_cast<std::size_t>(rng_.pick(0, 8))]);
                if (v < r.v0 + 3) {
                    p_.put(back + 3 * du(out), 1, v, "birch_planks");
                    p_.put(back + 3 * du(out), 2, v, v == r.v0 + 1 ? "potted_pink_tulip" : "air");
                }
            }
        }
        for (int v = kGate + 6; v < hub_v_ - 12; v += 9) {
            for (const int u : {mid_ - 3, mid_ + 3}) {
                lamp(p_, u, v, "dark_oak_fence", 4);
            }
            flower_bed(p_, {mid_, v - 1, mid_, v + 1}, rng_);
        }
        // Strings of flags across the street.
        for (int v = kGate + 10; v < hub_v_ - 12; v += 9) {
            for (int u = mid_ - 7; u <= mid_ + 7; ++u) {
                p_.put_if_air(u, 7, v, "iron_chain[axis=" + std::string(p_.axis("x", true).contains("axis=x") ? "x]" : "z]"));
                if (u % 2 == 0) {
                    p_.put_if_air(u, 6, v, c_.of(u % 6 == 0 ? c_.first : u % 6 == 2 || u % 6 == -4 ? c_.second : c_.third, "wool_slab[type=top]"));
                }
            }
        }
    }

    void hub() {
        pave_disc(p_, mid_, hub_v_, 15, square_);
        carousel(p_, mid_, hub_v_, c_);
        for (int k = 0; k < 8; ++k) {
            const double angle = k * 0.7854 + 0.3927;
            const int u = static_cast<int>(std::lround(mid_ + std::cos(angle) * 12)), v = static_cast<int>(std::lround(hub_v_ + std::sin(angle) * 12));
            if (k % 2 == 0) {
                lamp(p_, u, v, "dark_oak_fence", 4);
            } else {
                flower_bed(p_, {u - 1, v - 1, u + 1, v + 1}, rng_);
            }
        }
        // One lane on each side leads outwards from here; the ways to the rides join it.
        const int reach = W_ > D_ ? 40 : 22;
        for (const int side : {-1, 1}) {
            pave_along(p_, curve(std::vector<P2>{{mid_ + side * 13.0, hub_v_ + 0.0}, {mid_ + side * (13.0 + reach) / 1.6, hub_v_ - 1.0}, {mid_ + side * (10.0 + reach), hub_v_ + 0.0}}), 3.2, walk_);
        }
    }

    // White walls, slender towers and coloured points; a passage leads through to the lake.
    void castle(int u, int v) {
        const Mix wall = p_.world().mix({{"white_concrete", 3}, {"smooth_quartz", 1}, {"calcite", 1}});
        const Mix roof(p_.id(c_.of(c_.first == "red" ? "blue" : c_.first, "concrete"))), roof2(p_.id(c_.of(c_.first == "red" ? "light_blue" : c_.first, "terracotta")));
        const Mix gold(p_.id("gold_block"));
        const std::string panes = c_.of(c_.third, "stained_glass");
        const auto turret = [&](int tu, int tv, double radius, int tall, int point) {
            round_tower(p_, tu, tv, radius, 1, tall, wall);
            ring(tu, tv, radius, tall, wall);
            ring(tu, tv, radius - 1, tall / 2, Mix(p_.id("smooth_quartz")));
            for (int h = 6; h < tall - 1; h += 5) {
                for (const Side side : all_sides) {
                    const int r = static_cast<int>(radius);
                    p_.put(tu + r * du(side), h, tv + r * dv(side), panes);
                    p_.put(tu + r * du(side), h + 1, tv + r * dv(side), panes);
                }
            }
            spire(p_, tu, tv, radius + 1.2, tall + 1, point, roof, roof2);
            p_.put(tu, tall + point + 2, tv, gold);
            p_.put(tu, tall + point + 3, tv, "end_rod[facing=up]");
        };
        // The body, stepped back twice.
        for (int layer = 0; layer < 3; ++layer) {
            const int half_u = 11 - 3 * layer, half_v = 7 - 2 * layer, from = 1 + 9 * layer, to = 9 + 9 * layer;
            for (int b = -half_v; b <= half_v; ++b) {
                for (int a = -half_u; a <= half_u; ++a) {
                    const bool shell = std::abs(a) == half_u || std::abs(b) == half_v;
                    p_.mark(u + a, v + b, Cover::built);
                    for (int h = from; h <= to; ++h) {
                        if (shell) {
                            const bool window = (std::abs(b) == half_v ? std::abs(a) % 4 == 2 : std::abs(b) % 3 == 1) && h - from >= 4 && h - from <= 6;
                            p_.put(u + a, h, v + b, window ? Mix(p_.id(panes)) : h == to ? Mix(p_.id("smooth_quartz")) : wall);
                        } else {
                            p_.put(u + a, h, v + b, h == to ? Mix(p_.id("smooth_quartz")) : Mix(air));
                        }
                    }
                    if (shell && (a + b) % 2 == 0) {
                        p_.put(u + a, to + 1, v + b, wall);
                    }
                }
            }
        }
        turret(u, v, 3.6, 36, 14);
        for (const int a : {-1, 1}) {
            turret(u + a * 11, v - 7, 3.2, 17, 10);
            turret(u + a * 11, v + 7, 3.2, 23, 11);
            turret(u + a * 6, v - 3, 2.4, 27, 10);
        }
        // The passage, with a lit vault.
        for (int b = -8; b <= 8; ++b) {
            for (int a = -3; a <= 3; ++a) {
                const int tall = 6 - (std::abs(a) > 1) - (std::abs(a) > 2);
                for (int h = 1; h <= 7; ++h) {
                    if (std::abs(a) < 3 && h <= tall) {
                        p_.put(u + a, h, v + b, air);
                    } else if (std::abs(b) <= 7) {
                        p_.put(u + a, h, v + b, std::abs(b) == 7 ? Mix(p_.id(c_.of(c_.second, "terracotta"))) : wall);
                    }
                }
                p_.put(u + a, 0, v + b, std::abs(a) < 3 ? square_.middle : square_.edge);
                p_.mark(u + a, v + b, std::abs(a) < 3 ? Cover::path : Cover::built);
            }
            if (b % 5 == 0) {
                p_.put(u, 6, v + b, "lantern[hanging=true]");
                p_.put(u, 7, v + b, "smooth_quartz");
            }
        }
        castle_back_ = v + 9;
    }

    // Water behind the castle, with the platform from which the fireworks go up.
    void lake() {
        const int cv = castle_back_ + 13;
        // Beside it, in the wide plan, swings the ship.
        const int cu = W_ > D_ ? mid_ - 5 : mid_;
        const double ru = 17, rv = 8.5;
        const std::uint64_t shore = rng_.bits();
        const Rect2 around{cu - 20, cv - 12, cu + 20, std::min(D_ - 5, cv + 12)};
        const auto wet = [&](int u, int v) {
            return around.contains(u, v) && std::hypot((u - cu) / ru, (v - cv) / rv) + 0.3 * (noise2(shore, u / 7.0, v / 7.0) - 0.5) < 1;
        };
        pave_along(p_, curve(std::vector<P2>{{mid_ + 0.0, castle_back_ - 1.0}, {mid_ + 0.0, castle_back_ + 2.5}}), 3.4, walk_);
        for (int v = around.v0; v <= around.v1; ++v) {
            for (int u = around.u0; u <= around.u1; ++u) {
                bool beside = false;
                for (int b = -1; b <= 1; ++b) {
                    for (int a = -1; a <= 1; ++a) {
                        beside |= wet(u + a, v + b);
                    }
                }
                if (beside && !wet(u, v)) {
                    p_.put(u, 0, v, "smooth_stone");
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        dig_water(p_, around, 2, p_.world().mix({{"light_blue_terracotta", 1}, {"clay", 1}}), wet);
        for (int b = -3; b <= 3; ++b) {
            for (int a = -7; a <= 7; ++a) {
                const bool edge = std::abs(b) == 3 || std::abs(a) == 7;
                p_.put(cu + a, 0, cv + b, "spruce_planks");
                p_.put(cu + a, 1, cv + b, edge ? "spruce_slab[type=bottom]" : "smooth_stone");
                if (!edge && a % 2 == 0 && b % 2 == 0) {  // mortars in rows, aimed at the sky
                    p_.put(cu + a, 2, cv + b, p_.id("dispenser[facing=up,triggered=false]"));
                    if ((a + b) % 4 == 0) {
                        p_.put(cu + a, 3, cv + b, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
                    }
                }
            }
        }
        for (const int a : {-7, 7}) {
            for (int h = 2; h <= 5; ++h) {
                p_.put(cu + a, h, cv, h == 5 ? "lantern[hanging=false]" : "iron_bars");
            }
        }
        // Benches along the near bank look at it.
        for (const int a : {-12, -7, 7, 12}) {
            if (p_.cover(mid_ + a, cv - 11) != Cover::built && p_.cover(mid_ + a, cv - 11) != Cover::water) {
                bench(p_, mid_ + a, cv - 11, Side::back, "birch");
            }
        }
        lake_end_ = std::min(D_ - 5, cv + 11);
    }

    void rides() {
        const auto add = [&](P2 door) { doors_.push_back(door); };
        // The great rides have rows of rails to queue in, close to their doors.
                const auto wait_for = [&](P2 door) {
            add(door);
            popular_.push_back(door);
        };
        const auto stay = [&](const Rect2& r, std::string_view fence) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    if ((u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1) && p_.get(u, 1, v) == air && p_.cover(u, v) != Cover::path && p_.cover(u, v) != Cover::built) {
                        p_.put(u, 1, v, fence);
                        p_.mark(u, v, Cover::planted);
                    }
                }
            }
        };
        if (W_ > D_) {
            const Rect2 coaster{6, 50, mid_ - 26, D_ - 6}, flume{W_ - 48, hub_v_ + 6, W_ - 6, D_ - 6};
            wait_for(roller_coaster(p_, coaster, c_, rng_));
            stay({coaster.u0, coaster.v0 + 1, coaster.u1, coaster.v1}, "birch_fence");
            add(haunted_house(p_, {8, kGate + 2, 33, kGate + 22}, rng_));
            add(maze(p_, {W_ - 33, kGate + 5, W_ - 6, kGate + 5 + 27}, rng_));
            wait_for(log_flume(p_, flume, rng_));
            wait_for(ferris_wheel(p_, mid_ + 37, kGate + 14, 15, c_));
            add(drop_tower(p_, mid_ - 34, kGate + 12, 42, c_));
            add(swinging_ship(p_, mid_ + 27, D_ - 15, rng_.range(0.3, 0.75) * (rng_.chance(0.5) ? 1 : -1), {c_.second, c_.first, c_.third}));
        } else {
            const Rect2 coaster{6, D_ - 57, W_ - 7, D_ - 6};
            wait_for(roller_coaster(p_, coaster, c_, rng_));
            stay({coaster.u0, coaster.v0 + 1, coaster.u1, coaster.v1}, "birch_fence");
            add(haunted_house(p_, {6, kGate + 2, 31, kGate + 22}, rng_));
            add(maze(p_, {W_ - 33, kGate + 5, W_ - 6, kGate + 5 + 24}, rng_));
            wait_for(log_flume(p_, {5, hub_v_ + 5, 41, hub_v_ + 54}, rng_));
            wait_for(ferris_wheel(p_, W_ - 23, hub_v_ + 13, 14, c_));
            add(drop_tower(p_, W_ - 13, hub_v_ + 32, 42, c_));
            add(swinging_ship(p_, W_ - 25, hub_v_ + 48, rng_.range(0.3, 0.75) * (rng_.chance(0.5) ? 1 : -1), {c_.second, c_.first, c_.third}));
        }
    }

    void queues() {
        for (const P2& door : popular_) {
            if (const auto spot = free_spot(p_, 9, 7, door, 1, 18)) {
                queue_lanes(p_, *spot, "birch_fence");
                pave_way(p_, {spot->u0 + 1.0, spot->v0 - 1.0}, door, 1.1, walk_);
                pave_way(p_, {spot->u1 - 1.0, spot->v1 + 1.0}, door, 1.1, walk_);
            }
        }
    }

    // Food, seats, bins and lamps beside the ways.
    void dress() {
        static constexpr std::array kStripes{"red", "yellow", "lime", "orange", "light_blue", "pink"};
        for (int i = 0; i < 9; ++i) {
            const double angle = i * 0.7 + 0.35;
            const auto spot = free_spot(p_, 5, 5, {mid_ + std::cos(angle) * (18 + 3.0 * i), hub_v_ + std::sin(angle) * 17}, 1, 14);
            if (!spot) {
                continue;
            }
            const Side faces = std::abs(spot->mid_v() - hub_v_) < 9 ? (spot->mid_v() < hub_v_ ? Side::back : Side::front) : (spot->mid_u() < mid_ ? Side::right : Side::left);
            kiosk(p_, spot->mid_u(), spot->mid_v(), faces, kStripes[static_cast<std::size_t>(i) % 6], "white", rng_);
            pave_way(p_, {spot->mid_u() + 3.0 * du(faces), spot->mid_v() + 3.0 * dv(faces)}, {mid_ + (spot->mid_u() < mid_ ? -12.0 : 12.0), hub_v_ + 0.0}, 1.5, walk_);
            if (const auto seat = free_spot(p_, 3, 3, {spot->mid_u() + 6.0, spot->mid_v() + 0.0}, 0, 8)) {
                parasol(p_, seat->mid_u(), seat->mid_v(), kStripes[static_cast<std::size_t>(i + 2) % 6]);
            }
        }
        for (int v = kGate + 4; v < D_ - 6; v += 2) {
            for (int u = 6; u < W_ - 6; u += 2) {
                if (p_.cover(u, v) != Cover::free) {
                    continue;
                }
                for (const Side side : all_sides) {
                    if (p_.cover(u + du(side), v + dv(side)) != Cover::path) {
                        continue;
                    }
                    const double roll = unit_at(p_.seed(), u, 40, v);
                    if (roll < 0.09) {
                        lamp(p_, u, v, "dark_oak_fence", 3);
                    } else if (roll < 0.15 && p_.all_free({u - 1, v, u + 1, v}) && dv(side) != 0) {
                        bench(p_, u, v, side, "birch");
                    } else if (roll < 0.18) {
                        bin(p_, u, v);
                    } else if (roll < 0.24 && p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                        flower_bed(p_, {u - 1, v - 1, u + 1, v + 1}, rng_);
                    }
                    break;
                }
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_, mid_;
    Colours c_{};
    Paving walk_, square_;
    int hub_v_ = 0, castle_back_ = 0, lake_end_ = 0;
    std::vector<P2> doors_, popular_;
};

}  // namespace

void build_theme_park(World& world, const Atlas& atlas, const Site& site) { ThemePark(world, atlas, site).build(); }
