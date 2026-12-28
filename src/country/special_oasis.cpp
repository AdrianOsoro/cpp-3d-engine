// A town of clay round a pool in the desert: a street of shade and stalls, an inn for caravans, houses one climbs onto in
// the evening, a tower that finds its way back to travellers by night, and a well one walks down into, eleven steps deep.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kPoolV = 61;
constexpr int kInnV = 18;
constexpr std::string_view kDoorWood = "acacia";

class OasisTown {
public:
    OasisTown(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "oasis town"), rng_(stream_seed(p_.seed(), "layout")), noise_(rng_.bits()), cu_(p_.width() / 2),
          lane_{world.mix({{"packed_mud", 3}, {"smooth_sandstone", 2}, {"cut_sandstone", 1}}), world.mix({{"cut_sandstone", 1}}), "smooth_sandstone_slab"} {
        clay_[0] = world.mix({{"packed_mud", 5}, {"mud_bricks", 2}, {"brown_terracotta", 1}});
        clay_[1] = world.mix({{"smooth_sandstone", 4}, {"sandstone", 2}, {"white_terracotta", 1}});
        clay_[2] = world.mix({{"terracotta", 4}, {"packed_mud", 2}, {"orange_terracotta", 1}});
        clay_[3] = world.mix({{"white_terracotta", 4}, {"calcite", 2}, {"smooth_sandstone", 1}});
        tile_ = rng_.of(std::array<std::string_view, 3>{"cyan", "blue", "green"});
    }

    void build() {
        pool();
        bazaar();
        gate();
        inn();
        well();
        tower();
        houses();
        pave(p_, {cu_ - 3, 0, cu_ + 3, 17}, lane_);
        car_park(p_, {cu_ + 8, 1, cu_ + 42, 15}, 0.5, rng_);
        pave(p_, {cu_ + 4, 6, cu_ + 8, 10}, lane_);
        palms();
        plant_rest(p_, 0.03, 0.10, 0.02);
        build_drive(p_, cu_, 2.5, asphalt(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    double shore(double u, double v) const { return std::hypot((u - cu_) / 13.5, (v - kPoolV) / 10.0) + 0.35 * (noise2(noise_, u / 7.0, v / 7.0) - 0.5); }

    void pool() {
        const Rect2 round{cu_ - 21, 40, cu_ + 21, 80};
        for (int v = round.v0; v <= round.v1; ++v) {
            for (int u = round.u0; u <= round.u1; ++u) {
                const double d = shore(u, v);
                if (d > 1.0 && d < 1.24) {
                    p_.put(u, 0, v, "grass_block[snowy=false]");
                    if (unit_at(noise_, u, 1, v) < 0.35) {
                        p_.put(u, 1, v, unit_at(noise_, u, 2, v) < 0.3 ? "fern" : "short_grass");
                    }
                    p_.mark(u, v, Cover::planted);
                } else if (d >= 1.24 && d < 1.55) {
                    p_.put(u, 0, v, lane_.middle);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        dig_water(p_, round, 3, w().mix({{"sandstone", 2}, {"clay", 1}}), [&](int u, int v) { return shore(u, v) <= 1.0; });
        for (int i = 0; i < 14; ++i) {
            const int u = rng_.pick(cu_ - 11, cu_ + 11), v = rng_.pick(53, 69);
            if (shore(u, v) < 0.92 && shore(u, v) > 0.6) {
                p_.put(u, 1, v, "lily_pad");
            }
        }
        // A landing where jars used to be filled; two are still there.
        for (int u = cu_ - 2; u <= cu_ + 2; ++u) {
            for (int v = 47; v <= 55; ++v) {
                p_.put(u, 0, v, "cut_sandstone");
                p_.put(u, 1, v, air);
                p_.mark(u, v, Cover::path);
            }
        }
        for (const int u : {cu_ - 2, cu_ + 2}) {
            p_.put(u, 1, 55, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
            p_.put(u, 1, 53, "lantern[hanging=false]");
        }
    }

    void palm(int u, int v) {
        const int tall = rng_.pick(7, 11), g = p_.top(u, v);
        const double lean = rng_.range(0, 6.28), much = rng_.range(0, 2.4);
        int tu = u, tv = v;
        for (int h = 1; h <= tall; ++h) {
            const double t = static_cast<double>(h) / tall;
            const int nu = static_cast<int>(std::lround(u + std::cos(lean) * much * t * t)), nv = static_cast<int>(std::lround(v + std::sin(lean) * much * t * t));
            if (nu != tu && nv != tv) {
                p_.put(nu, g + h - 1, tv, "stripped_jungle_wood[axis=y]");
            }
            tu = nu;
            tv = nv;
            p_.put(tu, g + h, tv, "stripped_jungle_wood[axis=y]");
        }
        const Mix leaf(p_.id("jungle_leaves[persistent=true]"));
        p_.put(tu, g + tall + 1, tv, leaf);
        for (int i = 0; i < 8; ++i) {
            const double a = i * std::numbers::pi / 4 + lean;
            const double reach = i % 2 == 0 ? 4.4 : 3.4;
            for (double t = 0.8; t <= reach; t += 0.4) {
                p_.put_if_air(static_cast<int>(std::lround(tu + std::cos(a) * t)), g + tall + 1 - static_cast<int>(std::lround(t * t * 0.13)), static_cast<int>(std::lround(tv + std::sin(a) * t)), leaf);
            }
        }
        p_.put_if_air(tu + 1, g + tall, tv, "brown_terracotta");  // dates
        p_.mark(u, v, Cover::planted);
    }

    void palms() {
        for (int i = 0; i < 90; ++i) {
            const int u = rng_.pick(3, p_.width() - 4), v = rng_.pick(3, p_.depth() - 4);
            const double d = shore(u, v);
            const bool by_pool = d > 1.02 && d < 1.24;
            if ((by_pool || (d > 1.7 && i % 3 == 0 && p_.all_free({u - 3, v - 3, u + 3, v + 3}))) && p_.cover(u, v) != Cover::water && near_palm(u, v)) {
                palm(u, v);
                palms_.push_back({u, v});
            }
        }
    }
    bool near_palm(int u, int v) const {
        return std::ranges::none_of(palms_, [&](const auto& at) { return std::hypot(at.first - u, at.second - v) < 4; });
    }

    void gate() {
        const Mix& wall = clay_[1];
        for (int u = cu_ - 8; u <= cu_ + 8; ++u) {
            const int a = std::abs(u - cu_);
            for (int v = 15; v <= 18; ++v) {
                for (int h = 1; h <= (a > 4 ? 11 : 10); ++h) {
                    const bool open = a <= 3 && h <= 7 - (a == 3 ? 2 : a == 2 ? 1 : 0);
                    p_.put(u, h, v, open ? Mix(air) : h == 9 && a % 2 == 0 ? Mix(p_.id(std::string(tile_) + "_glazed_terracotta[facing=north]")) : wall);
                }
                if (a % 2 == 0) {
                    p_.put(u, a > 4 ? 12 : 11, v, wall);
                }
                p_.mark(u, v, a <= 3 ? Cover::path : Cover::built);
            }
        }
        for (const int u : {cu_ - 6, cu_ + 6}) {
            p_.put(u, 5, 14, "stripped_acacia_log[axis=y]");
            p_.put(u, 6, 14, "lantern[hanging=false]");
        }
        p_.put(cu_, 7, 16, "lantern[hanging=true]");
    }

    // The covered street: goods on both sides, and strips of cloth hung across from roof to roof.
    void bazaar() {
        pave(p_, {cu_ - 3, 19, cu_ + 3, 47}, lane_);
        static constexpr std::array<std::string_view, 6> kCloth{"red", "orange", "yellow", "light_blue", "purple", "white"};
        static constexpr std::array<std::array<std::string_view, 3>, 6> kGoods{{
            {"orange_wool", "yellow_wool", "red_wool"},  // spices, heaped
            {"red_carpet", "blue_carpet", "purple_carpet"},
            {"decorated_pot[cracked=false,facing=north,waterlogged=false]", "flower_pot", "decorated_pot[cracked=false,facing=north,waterlogged=false]"},
            {"melon", "pumpkin", "cake[bites=0]"},
            {"lantern[hanging=false]", "waxed_copper_bulb[lit=true,powered=false]", "lantern[hanging=false]"},
            {"brown_mushroom_block", "honeycomb_block", "hay_block[axis=y]"},
        }};
        int shift = rng_.pick(0, 5);
        for (int v = 20; v <= 42; v += 6) {
            for (const int side : {-1, 1}) {
                const Rect2 shop{side < 0 ? cu_ - 9 : cu_ + 4, v, side < 0 ? cu_ - 4 : cu_ + 9, v + 4};
                const int out = side < 0 ? shop.u1 : shop.u0, back = side < 0 ? shop.u0 : shop.u1;
                const Mix& wall = clay_[static_cast<std::size_t>(shift) % 4];
                for (int b = shop.v0; b <= shop.v1; ++b) {
                    for (int a = shop.u0; a <= shop.u1; ++a) {
                        const bool rim = a == back || b == shop.v0 || b == shop.v1;
                        p_.put(a, 0, b, "smooth_sandstone");
                        for (int h = 1; h <= 4; ++h) {
                            p_.put(a, h, b, rim ? wall : h == 4 ? Mix(p_.id("stripped_acacia_wood[axis=y]")) : Mix(air));
                        }
                        if (rim || a == out) {
                            p_.put(a, 5, b, (a + b) % 2 == 0 ? wall : Mix(air));
                        }
                        p_.mark(a, b, Cover::built);
                    }
                }
                const auto& goods = kGoods[static_cast<std::size_t>(shift) % kGoods.size()];
                for (int k = 0; k < 3; ++k) {
                    if (k != 1) {
                        p_.put(out, 1, shop.v0 + 1 + k, p_.facing("barrel", side < 0 ? Side::right : Side::left, "open=false"));
                        p_.put(out, 2, shop.v0 + 1 + k, goods[static_cast<std::size_t>(k)]);
                    }
                    p_.put(back - side, 1, shop.v0 + 1 + k, k == 1 ? "chiseled_bookshelf[facing=north,slot_0_occupied=false,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=true,slot_5_occupied=false]" : "barrel[facing=up,open=false]");
                    p_.put(back - side, 2, shop.v0 + 1 + k, goods[static_cast<std::size_t>(k)]);
                }
                p_.put(out - side * -2, 3, shop.v0 + 2, "lantern[hanging=true]");
                ++shift;
            }
            // The cloth sags in the middle.
            const std::string_view colour = kCloth[static_cast<std::size_t>(shift) % kCloth.size()], other = kCloth[static_cast<std::size_t>(shift + 2) % kCloth.size()];
            for (int b = v; b <= v + 4; ++b) {
                for (int a = -4; a <= 4; ++a) {
                    const int k = std::abs(a);
                    p_.put(cu_ + a, k >= 3 ? 6 : 5, b, std::string((b - v) % 2 == 0 ? colour : other) + (k == 4 || k == 2 ? "_wool_slab[type=top]" : k == 3 ? "_wool_slab[type=bottom]" : "_wool_slab[type=bottom]"));
                }
            }
            p_.put(cu_, 5, v + 2, std::string(colour) + "_wool");
            p_.put(cu_, 4, v + 2, "lantern[hanging=true]");
        }
    }

    // An inn round a court: animals and goods below, beds above, one great door.
    void inn() {
        const Rect2 r{cu_ + 14, kInnV, cu_ + 42, kInnV + 26};
        const Mix& wall = clay_[1];
        constexpr int kUp = 5, kTop = 10;
        const auto inset = [&](int u, int v) { return std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v}); };
        p_.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const int in = inset(u, v);
                // Rooms four deep, then a gallery two deep, then the court.
                const int along = (v - r.v0 == in || r.v1 - v == in) ? u - r.u0 : v - r.v0;
                const bool post = in == 7 && along % 4 == 3, party = in < 5 && in > 0 && along % 6 == 0;
                p_.put(u, 0, v, in >= 7 ? lane_.middle : Mix(p_.id("cut_sandstone")));
                for (int h = 1; h <= kTop + 1; ++h) {
                    const bool floor = h == kUp || h == kTop;
                    if (in > 7) {
                        continue;
                    }
                    if (in == 0 || in == 5 || party || post) {
                        p_.put(u, h, v, h <= kTop ? wall : in == 0 && along % 2 == 0 ? wall : Mix(air));
                    } else if (floor) {
                        p_.put(u, h, v, h == kTop && in > 5 ? "acacia_slab[type=bottom]" : "acacia_planks");
                    }
                    if (in == 7 && !post && (h == kUp || h == kUp - 1)) {
                        p_.put(u, h, v, h == kUp ? "cut_sandstone" : "smooth_sandstone_slab[type=top]");
                    }
                    if (in == 7 && !post && h == kUp + 1) {
                        p_.put(u, h, v, "acacia_fence");
                    }
                }
            }
        }
        // Doors and beds, room by room.
        for (int floor = 0; floor < 2; ++floor) {
            const int f = floor * kUp;
            for (const Side side : all_sides) {
                const bool along_u = dv(side) != 0;
                const int length = along_u ? r.width() : r.depth();
                for (int i = 9; i + 3 < length - 5; i += 6) {
                    const auto at = [&](int k, int in) {
                        const int u = along_u ? r.u0 + k : side == Side::left ? r.u0 + in : r.u1 - in, v = !along_u ? r.v0 + k : side == Side::front ? r.v0 + in : r.v1 - in;
                        return std::pair{u, v};
                    };
                    const auto [du0, dv0] = at(i, 5);
                    for (int h = 1; h <= 3; ++h) {
                        p_.put(du0, f + h, dv0, h == 3 ? wall : Mix(air));
                    }
                    p_.door(du0, f + 1, dv0, side, kDoorWood);
                    if (floor == 1) {
                        const auto [bu, bv] = at(i + 1, 1);
                        p_.bed(bu, f + 1, bv, along_u ? Side::left : Side::front, tile_);
                        const auto [cu, cv] = at(i - 2, 2);
                        p_.put(cu, f + 1, cv, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
                    } else {
                        const auto [bu, bv] = at(i + 1, 1);
                        p_.put(bu, f + 1, bv, i % 12 == 9 ? "hay_block[axis=y]" : "barrel[facing=up,open=false]");
                    }
                    const auto [lu, lv] = at(i, 2);
                    p_.put(lu, f + kUp - 1, lv, "lantern[hanging=true]");
                    const auto [wu, wv] = at(i, 0);
                    p_.put(wu, f + 3, wv, "acacia_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
                }
            }
        }
        // The great door, towards the bazaar.
        const int mv = r.mid_v();
        for (int u = r.u0; u <= r.u0 + 7; ++u) {
            for (int v = mv - 2; v <= mv + 2; ++v) {
                for (int h = 1; h <= 4; ++h) {
                    p_.put(u, h, v, std::abs(v - mv) == 2 ? wall : Mix(air));
                }
                p_.put(u, 0, v, lane_.middle);
            }
        }
        for (int h = 1; h <= kTop + 3; ++h) {
            for (int v = mv - 4; v <= mv + 4; ++v) {
                const int a = std::abs(v - mv);
                if (a > 1 || h > 4) {
                    p_.put(r.u0 - 1, h, v, a == 4 || h == kTop + 3 ? wall : Mix(p_.id(a == 3 || h == kTop + 2 ? std::string(tile_) + "_terracotta" : "smooth_sandstone")));
                }
            }
        }
        pave(p_, {cu_ + 10, mv - 1, r.u0 - 2, mv + 1}, lane_);
        for (int v = mv - 1; v <= mv + 1; ++v) {
            p_.put(r.u0 - 1, 0, v, lane_.middle);
        }
        // Up to the gallery, beside the door, and a well in the court.
        for (int i = 0; i < kUp; ++i) {
            const int v = mv + 4 + i, u = r.u0 + 8;
            for (int h = 1; h <= i; ++h) {
                p_.put(u, h, v, wall);
            }
            p_.put(u, i + 1, v, p_.stairs("smooth_sandstone", Side::back));
            p_.put(u - 1, kUp + 1, v, i == kUp - 1 ? "air" : "acacia_fence");
        }
        const int last = mv + 4 + kUp;
        p_.fill(r.u0 + 8, 1, last, r.u0 + 8, kUp, last, wall);
        p_.put(r.u0 + 7, kUp + 1, last, air);
        p_.put(r.u0 + 7, kUp, last, "cut_sandstone");
        ring(p_, r.mid_u(), mv, 1.2, 2.4, 1, 1, Mix(p_.id("cut_sandstone")));
        dig_water(p_, {r.mid_u() - 1, mv - 1, r.mid_u() + 1, mv + 1}, 3, Mix(p_.id("sandstone")), [&](int u, int v) { return std::abs(u - r.mid_u()) + std::abs(v - mv) <= 1; });
        ring(p_, r.mid_u(), mv, 1.2, 2.4, 0, 0, Mix(p_.id("cut_sandstone")));
        p_.put(r.u0 + 10, 1, r.v0 + 9, p_.facing("chest", Side::back, "type=single,waterlogged=false"));
        for (const int v : {r.v0 + 10, r.v1 - 10}) {
            for (const int u : {r.u0 + 11, r.u1 - 11}) {
                p_.put(u, 1, v, "acacia_fence");
                p_.put(u, 2, v, "lantern[hanging=false]");
            }
        }
    }

    // A well one walks down into: every side is a stair, and the air gets cooler with each step.
    void well() {
        const int mu = cu_ - 28, mv = 31;
        constexpr int kHalf = 13, kDeep = 11;
        const Mix stone = w().mix({{"cut_sandstone", 3}, {"smooth_sandstone", 2}, {"sandstone", 1}});
        for (int v = mv - kHalf; v <= mv + kHalf; ++v) {
            for (int u = mu - kHalf; u <= mu + kHalf; ++u) {
                const int a = std::abs(u - mu), b = std::abs(v - mv), ring = std::max(a, b), down = kHalf - ring - 1;
                if (ring == kHalf) {
                    p_.set_top(u, v, 0, stone, stone);
                    const bool gap = std::min(a, b) <= 2;
                    if (!gap) {
                        p_.put(u, 1, v, "sandstone_wall");
                    }
                    p_.mark(u, v, Cover::built);
                    continue;
                }
                const int depth = std::min(down, kDeep);
                if (down >= kDeep) {
                    for (int h = 0; h > -kDeep; --h) {
                        p_.put(u, h, v, air);
                    }
                    p_.put(u, -kDeep, v, "water[level=0]");
                    p_.put(u, -kDeep - 1, v, "sea_lantern");
                    p_.mark(u, v, Cover::built);
                    continue;
                }
                p_.set_top(u, v, -depth, stone, stone);
                p_.mark(u, v, Cover::built);
                const Side out = a >= b ? (u < mu ? Side::left : Side::right) : (v < mv ? Side::front : Side::back);
                // Steps in the middle of each side and little crossing stairs elsewhere, set like a carpet's pattern.
                if (std::min(a, b) <= 2 || (std::min(a, b) + depth) % 6 < 3) {
                    if (depth > 0) {
                        p_.put(u, -depth, v, p_.stairs("smooth_sandstone", out));
                    }
                } else if (depth % 4 == 2 && (std::min(a, b) + depth) % 6 == 4) {
                    p_.put(u, -depth + 1, v, "lantern[hanging=false]");
                }
            }
        }
        // A pavilion on one side hangs over the water.
        const int hu = mu - 8;
        for (const int v : {mv - 4, mv + 4}) {
            for (const int u : {hu - 4, hu + 2}) {
                for (int h = std::min(0, p_.top(u, v)); h <= 5; ++h) {
                    p_.put(u, h, v, "chiseled_sandstone");
                }
            }
        }
        for (int v = mv - 5; v <= mv + 5; ++v) {
            for (int u = hu - 5; u <= hu + 3; ++u) {
                const bool rim = v == mv - 5 || v == mv + 5 || u == hu - 5 || u == hu + 3;
                p_.put(u, 6, v, rim ? "smooth_sandstone_slab[type=top]" : "smooth_sandstone");
            }
        }
        dome(p_, hu - 1, 7, mv, 3.6, 3.6, 1.1, Mix(p_.id(std::string(tile_) + "_terracotta")));
        p_.put(hu - 1, 5, mv, "lantern[hanging=true]");
        pave(p_, {mu + kHalf + 1, mv - 2, cu_ - 10, mv + 2}, lane_);
    }

    // A slender tower with a light, to bring travellers home.
    void tower() {
        const int u = cu_ + 13, v = 79, tall = rng_.pick(30, 36);
        const Mix& wall = clay_[3];
        for (int h = 1; h <= tall; ++h) {
            const double r = 4.6 - 1.2 * h / tall;
            ring(p_, u, v, r - 1.3, r, h, h, h % 9 == 0 ? Mix(p_.id(std::string(tile_) + "_terracotta")) : wall);
        }
        ring(p_, u, v, -1, 4.6, 0, 0, Mix(p_.id("cut_sandstone")));
        ring(p_, u, v, -1, 0.6, 1, tall, wall);
        spiral(p_, u, v, 2.7, 1, tall + 1, 2.4, "smooth_sandstone_slab");
        ring(p_, u, v, 2.9, 5.2, tall, tall, Mix(p_.id("smooth_sandstone")));
        ring(p_, u, v, 4.4, 5.2, tall + 1, tall + 1, Mix(p_.id("sandstone_wall")));
        for (int i = 0; i < 6; ++i) {
            const double a = i * std::numbers::pi / 3;
            for (int h = tall + 1; h <= tall + 4; ++h) {
                p_.put(static_cast<int>(std::lround(u + std::cos(a) * 3.6)), h, static_cast<int>(std::lround(v + std::sin(a) * 3.6)), "chiseled_sandstone");
            }
        }
        ring(p_, u, v, -1, 4.4, tall + 5, tall + 5, Mix(p_.id("smooth_sandstone")));
        dome(p_, u, tall + 6, v, 3.8, 4.6, 1.1, Mix(p_.id(std::string(tile_) + "_terracotta")));
        p_.put(u, tall + 11, v, "gold_block");
        p_.put(u, tall + 4, v, "ochre_froglight[axis=y]");
        for (int h = 1; h <= 3; ++h) {
            for (int b = v - 5; b <= v - 3; ++b) {
                p_.put(u, h, b, h == 3 ? wall : Mix(air));
            }
        }
        p_.mark(Rect2{u - 5, v - 5, u + 5, v + 5}, Cover::built);
        pave(p_, {u - 1, 72, u + 1, v - 5}, lane_);
        for (int k = tall + 1; k <= tall + 2; ++k) {  // the last step out onto the walk
            for (int a = -2; a <= 2; ++a) {
                p_.put_if_air(u, k, v, wall);
            }
        }
    }

    void house(const Rect2& r, Side front, int height, bool upper) {
        const Mix& wall = clay_[static_cast<std::size_t>(rng_.pick(0, 3))];
        const int top = upper ? height * 2 : height;
        p_.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
        for (int h = 0; h <= top + 1; ++h) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    const bool rim_u = u == r.u0 || u == r.u1, rim_v = v == r.v0 || v == r.v1, floor = h == 0 || h == height || h == top;
                    if (rim_u || rim_v) {
                        if (h <= top || (rim_u && rim_v) || (u + v) % 3 != 0) {
                            p_.put(u, h, v, wall);
                        }
                    } else {
                        p_.put(u, h, v, h == 0 ? "smooth_sandstone" : floor ? "acacia_planks" : "air");
                    }
                }
            }
        }
        // Beam ends under the roof, deep small windows, a door with a lamp.
        for (const Side side : all_sides) {
            const bool along = dv(side) != 0;
            const int length = along ? r.width() : r.depth();
            const auto at = [&](int i, int out) {
                return std::pair{along ? r.u0 + i : (side == Side::left ? r.u0 : r.u1) + du(side) * out, along ? (side == Side::front ? r.v0 : r.v1) + dv(side) * out : r.v0 + i};
            };
            for (int i = 1; i < length - 1; i += 2) {
                const auto [u, v] = at(i, 1);
                p_.put_if_air(u, top - 1, v, p_.axis("stripped_acacia_log", !along));
            }
            for (int level = height; level <= top; level += height) {
                for (int i = 2; i < length - 2; i += 3) {
                    if (side == front && level == height && std::abs(i - length / 2) < 2) {
                        continue;
                    }
                    const auto [u, v] = at(i, 0);
                    p_.put(u, level - 2, v, "orange_stained_glass_pane");
                }
            }
            if (side == front) {
                const auto [u, v] = at(length / 2, 0);
                p_.door(u, 1, v, across(side), kDoorWood);
                const auto [lu, lv] = at(length / 2 + 1, 1);
                p_.put(lu, 2, lv, p_.facing("wall_torch", side));
            }
        }
        // One room below, and the roof for the evening: carpets, jars and a shade.
        const int f = r.u1 - 1, b = r.v1 - 1;
        ladder(p_, f, b, 1, top, front == Side::back ? Side::right : Side::back);
        const int bu = r.u0 + 1, bv = front == Side::front ? r.v1 - 2 : r.v0 + 1;
        p_.bed(bu, upper ? height + 1 : 1, bv, Side::front, rng_.of(std::array<std::string_view, 4>{"red", "orange", "cyan", "yellow"}));
        if (upper) {
            p_.put(r.u0 + 1, 1, bv, "barrel[facing=up,open=false]");
            p_.put(r.u0 + 1, 1, bv + 1, p_.facing("furnace", Side::right, "lit=false"));
        }
        p_.put(r.mid_u(), height - 1, r.mid_v(), "lantern[hanging=true]");
        if (upper) {
            p_.put(r.mid_u(), top - 1, r.mid_v(), "lantern[hanging=true]");
        }
        const std::string_view rug = rng_.of(std::array<std::string_view, 4>{"red", "blue", "orange", "purple"});
        for (int v = r.v0 + 2; v <= r.v0 + 4; ++v) {
            for (int u = r.u0 + 2; u <= r.u0 + 4; ++u) {
                p_.put(u, top + 1, v, std::string(rug) + "_carpet");
                if (u > r.u0 + 1 && !(u == f && v == b)) {
                    p_.put_if_air(u, 1, v, std::string(rug) + "_carpet");
                }
                p_.put(u, top + 4, v, std::string((u + v) % 2 == 0 ? rug : "white") + "_wool_slab[type=bottom]");
            }
        }
        for (const int v : {r.v0 + 1, r.v0 + 5}) {
            for (const int u : {r.u0 + 1, r.u0 + 5}) {
                for (int h = top + 1; h <= top + 4; ++h) {
                    p_.put(u, h, v, "acacia_fence");
                }
            }
        }
    }

    void houses() {
        // Left and right of the pool, and behind it. Neighbours differ in height and size.
        int i = rng_.pick(0, 1);
        for (int v = 49; v + 10 < 88; v += 13) {
            house({cu_ - 34 + rng_.pick(0, 2), v, cu_ - 23, v + rng_.pick(8, 10)}, Side::right, 4, i % 2 == 0);
            house({cu_ + 23, v, cu_ + 33 + rng_.pick(0, 2), v + rng_.pick(8, 10)}, Side::left, 4, i % 2 == 1);
            ++i;
        }
        house({cu_ - 12, 80, cu_ - 2, 88}, Side::front, 5, false);
        pave(p_, {cu_ - 21, 46, cu_ - 19, 87}, lane_);
        pave(p_, {cu_ + 19, 46, cu_ + 21, 87}, lane_);
        pave(p_, {cu_ - 18, 76, cu_ + 18, 78}, lane_);
        pave(p_, {cu_ - 18, 46, cu_ + 18, 47}, lane_);
        for (const int v : {48, 74}) {
            lamp(p_, cu_ - 18, v, "acacia_fence", 3);
            lamp(p_, cu_ + 18, v, "acacia_fence", 3);
        }
    }

    Plot p_;
    Rng rng_;
    std::uint64_t noise_;
    int cu_;
    Paving lane_;
    std::array<Mix, 4> clay_{Mix(air), Mix(air), Mix(air), Mix(air)};
    std::string_view tile_;
    std::vector<std::pair<int, int>> palms_;
};

}  // namespace
}  // namespace special

void build_oasis_town(World& world, const Atlas& atlas, const Site& site) { special::OasisTown(world, atlas, site).build(); }
