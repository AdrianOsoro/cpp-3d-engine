// A botanical garden: a great palm house of iron and glass with a walk under its dome, three small houses with a climate
// each, beds laid out like a clock of flowers, and a quiet garden round a pond.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr int kHouseV = 48;
constexpr double kDome = 12.5;
constexpr int kWing = 31, kWalk = 9;  // reach of the wings; height of the walk

class BotanicalGarden {
public:
    BotanicalGarden(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "botanical garden"), rng_(stream_seed(p_.seed(), "layout")), cu_(p_.width() / 2), white_(rng_.chance(0.6)),
          rib_(world.id(white_ ? "smooth_quartz" : "waxed_oxidized_copper")), pane_(world.mix({{"light_blue_stained_glass", 1}, {"glass", 3}})) {}

    void build() {
        const Paving gravel = gravel_path(p_.world());
        pave(p_, {cu_ - 2, 0, cu_ + 2, 32}, gravel);
        clock_of_flowers();
        palm_house();
        entrance();
        small_houses();
        quiet_garden();
        rose_walk();
        car_park(p_, {cu_ + 7, 1, cu_ + 41, 15}, 0.6, rng_);
        pave(p_, {cu_ + 3, 6, cu_ + 7, 9}, gravel);
        plant_rest(p_, 0.12, 0.10, 0.10);
        build_drive(p_, cu_, 2.5, asphalt(p_.world()));
    }

private:
    // Twelve beds round a sundial, one for every month.
    void clock_of_flowers() {
        const double v0 = 24;
        static constexpr std::array<std::string_view, 12> kMonths{"white_tulip", "lily_of_the_valley", "azure_bluet", "pink_tulip", "red_tulip", "allium", "cornflower", "blue_orchid", "poppy", "orange_tulip", "dandelion", "oxeye_daisy"};
        for (int v = 15; v <= 33; ++v) {
            for (int u = cu_ - 10; u <= cu_ + 10; ++u) {
                const double d = std::hypot(u - cu_, v - v0), turn = (std::atan2(v - v0, u - cu_) + std::numbers::pi) / (2 * std::numbers::pi) * 12, part = turn - std::floor(turn);
                if (d > 9.6) {
                    continue;
                }
                const bool path = d < 2.6 || part * d < 0.62 || (1 - part) * d < 0.62 || d > 8.6;
                if (path) {
                    p_.put(u, 0, v, d < 2.6 ? "polished_andesite" : "gravel");
                    p_.put(u, 1, v, air);
                    p_.mark(u, v, Cover::path);
                } else {
                    p_.put(u, 0, v, "grass_block[snowy=false]");
                    p_.put(u, 1, v, kMonths[static_cast<std::size_t>(turn) % 12]);
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
        p_.put(cu_, 1, 24, "chiseled_stone_bricks");
        p_.put(cu_, 2, 24, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        p_.mark(cu_, 24, Cover::built);
    }

    // A shell of glass over any plan: `height` gives how tall it is at a place, 0 outside. Ribs run where `rib` says.
    template <typename Height, typename Rib>
    void glass(const Rect2& area, Height height, Rib rib) {
        for (int v = area.v0; v <= area.v1; ++v) {
            for (int u = area.u0; u <= area.u1; ++u) {
                const int top = height(u, v);
                if (top <= 0) {
                    continue;
                }
                int low = top;
                for (const Side side : all_sides) {
                    low = std::min(low, height(u + du(side), v + dv(side)));
                }
                const bool edge = low <= 0;
                p_.mark(u, v, Cover::built);
                for (int h = 1; h < top; ++h) {
                    p_.put(u, h, v, air);
                }
                for (int h = edge ? 1 : std::min(low + 1, top); h <= top; ++h) {
                    p_.put(u, h, v, edge && h == 1 ? Mix(p_.id("stone_bricks")) : rib(u, h, v) ? rib_ : pane_);
                }
            }
        }
    }

    int house_height(int u, int v) const {
        const double a = std::abs(u - cu_), b = std::abs(v - kHouseV), d = std::hypot(a, b);
        int h = 0;
        if (d <= kDome) {
            h = 7 + static_cast<int>(std::lround(12.5 * std::sqrt(1 - d * d / (kDome * kDome) * 0.98)));
        }
        if (a <= kWing && b <= 7.5) {
            h = std::max(h, 5 + static_cast<int>(std::lround(6.5 * std::sqrt(1 - b * b / 60.0))));
        }
        return h;
    }

    void palm_house() {
        const Rect2 all{cu_ - kWing - 1, kHouseV - 14, cu_ + kWing + 1, kHouseV + 14};
        glass(all, [&](int u, int v) { return house_height(u, v); },
              [&](int u, int h, int v) {
                  const double d = std::hypot(u - cu_, v - kHouseV);
                  if (d > kDome - 0.5) {
                      return std::abs(u - cu_) % 5 == 1 || h == 5 || (std::abs(u - cu_) == kWing && std::abs(v - kHouseV) % 4 == 0);
                  }
                  const double turn = std::atan2(v - kHouseV, u - cu_) / (std::numbers::pi / 8);
                  return std::abs(turn - std::round(turn)) * d < 0.9 || h == 7 || h == 14;
              });
        // A small lantern on top.
        ring(p_, cu_, kHouseV, -1, 2.6, 20, 20, Mix(rib_));
        ring(p_, cu_, kHouseV, 1.4, 2.4, 21, 22, pane_);
        ring(p_, cu_, kHouseV, -1, 2.6, 23, 23, Mix(rib_));
        p_.put(cu_, 24, kHouseV, "gold_block");
        // Beds and paths inside: a cross and a ring.
        const Mix soil = p_.world().mix({{"podzol[snowy=false]", 3}, {"moss_block", 2}, {"rooted_dirt", 1}});
        for (int v = all.v0; v <= all.v1; ++v) {
            for (int u = all.u0; u <= all.u1; ++u) {
                if (house_height(u, v) == 0) {
                    continue;
                }
                const double d = std::hypot(u - cu_, v - kHouseV);
                const bool path = std::abs(v - kHouseV) <= 1 || std::abs(u - cu_) <= 1 || std::abs(d - 8) < 1.1;
                p_.put(u, 0, v, path ? Mix(p_.id("polished_andesite")) : soil);
            }
        }
        // A spring in the middle.
        dig_water(p_, {cu_ - 3, kHouseV - 3, cu_ + 3, kHouseV + 3}, 1, Mix(p_.id("dark_prismarine")), [&](int u, int v) { return std::hypot(u - cu_, v - kHouseV) <= 2.6; });
        ring(p_, cu_, kHouseV, 2.6, 3.6, 0, 0, Mix(p_.id("mossy_stone_bricks")));
        p_.put(cu_, 0, kHouseV, "sea_lantern");
        // Palms and low growth, thicker away from the paths.
        const auto palm = [&](int u, int v, int tall) {
            p_.fill(u, 1, v, u, tall, v, "stripped_jungle_wood[axis=y]");
            for (int i = 0; i < 8; ++i) {
                const double a = i * std::numbers::pi / 4;
                for (double t = 0; t <= (i % 2 == 0 ? 3.2 : 2.6); t += 0.5) {
                    p_.put_if_air(u + static_cast<int>(std::lround(std::cos(a) * t)), tall + 1 - (t > 2 ? 1 : 0), v + static_cast<int>(std::lround(std::sin(a) * t)), "jungle_leaves[persistent=true]");
                }
            }
        };
        for (const auto& [a, b, tall] : {std::tuple{-5, -4, 13}, {5, -4, 11}, {-4, 5, 12}, {5, 4, 14}, {-17, -4, 7}, {-24, 4, 6}, {17, 4, 7}, {25, -4, 6}, {-28, -4, 6}, {28, 4, 5}}) {
            palm(cu_ + a, kHouseV + b, tall - (tall > 9 ? 3 : 0));
        }
        static constexpr std::array<std::string_view, 7> kGrowth{"fern", "jungle_leaves[persistent=true]", "azalea", "flowering_azalea", "blue_orchid", "fern", "pink_tulip"};
        for (int v = all.v0; v <= all.v1; ++v) {
            for (int u = all.u0; u <= all.u1; ++u) {
                const BlockId under = p_.get(u, 0, v);
                if (house_height(u, v) > 0 && p_.get(u, 1, v) == air && (under == p_.id("moss_block") || under == p_.id("podzol[snowy=false]")) && unit_at(p_.seed(), u, 5, v) < 0.45) {
                    p_.put(u, 1, v, kGrowth[static_cast<std::size_t>(unit_at(p_.seed(), u, 6, v) * 6.99)]);
                }
            }
        }
        // The walk under the dome, and the turning stair to it.
        ring(p_, cu_, kHouseV, 8.0, 10.2, kWalk, kWalk, Mix(rib_));
        ring(p_, cu_, kHouseV, 7.2, 8.0, kWalk + 1, kWalk + 1, Mix(p_.id("iron_bars")));
        ring(p_, cu_, kHouseV, 7.2, 8.0, kWalk, kWalk, Mix(rib_));
        for (const auto& [a, b] : {std::pair{8, 0}, {-8, 0}, {0, 8}, {0, -8}}) {
            // Brackets, clear of the paths' middle.
            p_.fill(cu_ + a + (b != 0 ? 2 : 0), 1, kHouseV + b + (a != 0 ? 2 : 0), cu_ + a + (b != 0 ? 2 : 0), kWalk - 1, kHouseV + b + (a != 0 ? 2 : 0), Mix(rib_));
        }
        spiral(p_, cu_, kHouseV, 9.4, 1, kWalk + 1, 0.55, white_ ? "smooth_quartz_slab" : "waxed_oxidized_cut_copper_slab");
        for (const int a : {-kWing + 4, -kWing + 12, kWing - 12, kWing - 4}) {
            hang_lamp(p_, cu_ + a, house_height(cu_ + a, kHouseV), kHouseV, 3);
        }
        for (int i = 0; i < 4; ++i) {
            const double t = (i + 0.5) * std::numbers::pi / 2;
            const int u = static_cast<int>(std::lround(cu_ + std::cos(t) * 5.8)), v = static_cast<int>(std::lround(kHouseV + std::sin(t) * 5.8));
            p_.put(u, 1, v, "polished_andesite_wall");
            p_.put(u, 2, v, "lantern[hanging=false]");
        }
        p_.put(cu_ + 6, 1, kHouseV - 2, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        // Doors: front, back, and at both ends of the wings.
        for (const Side side : all_sides) {
            const double out = dv(side) != 0 ? kDome : kWing;
            for (int k = -1; k <= 1; ++k) {
                for (int s = static_cast<int>(out) - 1; s <= static_cast<int>(out) + 1; ++s) {
                    const int u = cu_ + du(side) * s + (dv(side) != 0 ? k : 0), v = kHouseV + dv(side) * s + (du(side) != 0 ? k : 0);
                    p_.fill(u, 1, v, u, 3, v, "air");
                    p_.put(u, 0, v, "polished_andesite");
                }
            }
        }
        pave(p_, {cu_ - 2, 32, cu_ + 2, kHouseV - 13}, gravel_path(p_.world()));
        pave(p_, {cu_ - 2, kHouseV + 13, cu_ + 2, kHouseV + 18}, gravel_path(p_.world()));
        pave(p_, {cu_ - 40, kHouseV + 17, cu_ + 40, kHouseV + 19}, gravel_path(p_.world()));
        for (const int side : {-1, 1}) {
            const int from = cu_ + side * (kWing + 1), to = cu_ + side * (kWing + 6);
            pave(p_, {std::min(from, to), kHouseV - 1, std::max(from, to), kHouseV + 1}, gravel_path(p_.world()));
            pave(p_, {cu_ + side * (kWing + 6) - 1, kHouseV - 1, cu_ + side * (kWing + 6) + 1, kHouseV + 19}, gravel_path(p_.world()));
        }
    }

    // Tickets, seeds in small drawers, and a cup of tea.
    void entrance() {
        Hall hall;
        hall.walls = {cu_ - 24, 5, cu_ - 8, 14};
        hall.height = 4;
        hall.openings = {{Side::right, 4, 2}, {Side::back, 7, 2}};
        build_hall(p_, hall, make_skin(p_.world(), "white"));
        const Rect2& r = hall.walls;
        for (int u = r.u0 + 1; u <= r.u0 + 5; ++u) {
            p_.fill(u, 1, r.v0 + 1, u, 3, r.v0 + 1, u % 2 == 0 ? "barrel[facing=south,open=false]" : "chiseled_bookshelf[facing=south,slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=true,slot_5_occupied=true]");
        }
        p_.put(r.u0 + 1, 1, r.v1 - 1, p_.facing("chest", Side::front, "type=single,waterlogged=false"));
        for (int u = r.u0 + 10; u <= r.u0 + 12; ++u) {
            p_.put(u, 1, r.v0 + 2, "birch_slab[type=top]");
            p_.put(u, 2, r.v0 + 2, u % 2 == 0 ? "potted_azalea_bush" : "cake[bites=0]");
        }
        pave(p_, {r.u1 + 2, 8, cu_ - 3, 11}, gravel_path(p_.world()));
        for (const int u : {cu_ - 22, cu_ - 15}) {
            parasol(p_, u, 19, "green");
        }
    }

    void small_houses() {
        // Desert, mountain meadow, and a mist of ferns.
        const int first = rng_.pick(0, 2);
        for (int i = 0; i < 3; ++i) {
            const Rect2 r{cu_ + 7 + i * 12, 70, cu_ + 15 + i * 12, 86};
            const int mid = r.mid_u();
            glass(r, [&](int u, int v) { return r.contains(u, v) ? 3 + 4 - std::abs(u - mid) : 0; },
                  [&](int u, int h, int v) { return (v - r.v0) % 4 == 0 || u == mid || h == 3 || ((v == r.v0 || v == r.v1) && std::abs(u - mid) == 4); });
            const int kind = (first + i) % 3;
            for (int v = r.v0 + 1; v < r.v1; ++v) {
                for (int u = r.u0 + 1; u < r.u1; ++u) {
                    const bool path = u == mid;
                    const double roll = unit_at(p_.seed(), u, 7, v), pick = unit_at(p_.seed(), u, 8, v);
                    p_.put(u, 0, v, path ? "polished_andesite" : kind == 0 ? "sand" : kind == 1 ? "grass_block[snowy=false]" : "moss_block");
                    p_.put_if_air(u, -1, v, "dirt");
                    if (path) {
                        continue;
                    }
                    if (kind == 0) {
                        // Cactus must stand alone.
                        if ((u + v) % 2 == 0 && u > r.u0 + 1 && u < r.u1 - 1 && std::abs(u - mid) == 2 && v % 3 == 0) {
                            p_.put(u, 1, v, "cactus[age=0]");
                            p_.put(u, 2, v, "cactus[age=0]");  // three high, or in flower, it grows no more
                            p_.put(u, 3, v, pick < 0.5 ? "cactus[age=0]" : "cactus_flower");
                        } else if (roll < 0.12 && std::abs(u - mid) == 1) {
                            p_.put(u, 1, v, "dead_bush");
                        }
                    } else if (roll < 0.6) {
                        static constexpr std::array<std::string_view, 4> kAlpine{"cornflower", "azure_bluet", "white_tulip", "short_grass"};
                        static constexpr std::array<std::string_view, 4> kMist{"fern", "fern", "azalea", "blue_orchid"};
                        p_.put(u, 1, v, (kind == 1 ? kAlpine : kMist)[static_cast<std::size_t>(pick * 3.99)]);
                    }
                }
            }
            for (int h = 1; h <= 2; ++h) {
                p_.put(mid, h, r.v0, air);
            }
            p_.door(mid, 1, r.v0, Side::back, "birch");
            p_.put(mid, 5, r.mid_v(), "lantern[hanging=true]");
            p_.put(mid, 6, r.mid_v(), p_.world().state(rib_).substr(10));
            pave(p_, {mid - 1, 67, mid + 1, 69}, gravel_path(p_.world()));
        }
    }

    // Raked gravel, a crooked pine, a red bridge, and a hut to drink tea in.
    void quiet_garden() {
        const double mu = cu_ - 24, mv = 78;
        const auto pond = [&](int u, int v) { return std::hypot((u - mu) / 9.5, (v - mv) / 5.5) + 0.3 * (noise2(p_.seed(), u / 5.0, v / 5.0) - 0.5) < 1; };
        dig_water(p_, {cu_ - 38, 70, cu_ - 10, 87}, 2, Mix(p_.id("gravel")), pond);
        for (int u = static_cast<int>(mu) - 11; u <= static_cast<int>(mu) + 11; ++u) {
            const double t = (u - mu) / 11;
            const int half = static_cast<int>(std::lround(5.6 * (1 - t * t)));  // in half blocks
            for (int v = 77; v <= 79; ++v) {
                if (half > 0) {
                    p_.put(u, 1 + (half - 1) / 2, v, half % 2 == 1 ? "crimson_slab[type=bottom]" : "crimson_slab[type=top]");
                    if (v != 78) {
                        p_.put(u, 1 + (half - 1) / 2, v, "crimson_planks");
                        p_.put(u, 2 + (half - 1) / 2, v, "crimson_fence");
                    }
                }
                if (p_.cover(u, v) != Cover::water) {
                    if (half == 0) {
                        p_.put(u, 0, v, "gravel");
                    }
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        pave(p_, {cu_ - 14, 67, cu_ - 12, 79}, gravel_path(p_.world()));
        for (int i = 0; i < 6; ++i) {
            const double a = rng_.range(0, 6.28);
            const int u = static_cast<int>(std::lround(mu + std::cos(a) * 11)), v = static_cast<int>(std::lround(mv + std::sin(a) * 7));
            if (p_.cover(u, v) == Cover::free) {
                p_.put(u, 1, v, "stone_brick_wall");
                p_.put(u, 2, v, "lantern[hanging=false]");
                p_.put(u, 3, v, "stone_brick_slab[type=bottom]");
                p_.mark(u, v, Cover::built);
            }
        }
        // The hut, open towards the water.
        const Rect2 r{cu_ - 43, 74, cu_ - 37, 82};
        p_.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
        for (int v = r.v0 - 1; v <= r.v1 + 1; ++v) {
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                const bool in = r.contains(u, v);
                const int k = std::min({u - r.u0 + 1, r.u1 + 1 - u, v - r.v0 + 1, r.v1 + 1 - v});
                p_.fill(u, 1, v, u, 3, v, "air");
                if (in) {
                    p_.put(u, 0, v, "bamboo_planks");
                    const bool post = (u == r.u0 || u == r.u1) && (v - r.v0) % 4 == 0;
                    if (post || (u == r.u0)) {
                        p_.fill(u, 1, v, u, 3, v, post ? "stripped_dark_oak_log[axis=y]" : "white_terracotta");
                    }
                }
                p_.put(u, 4 + std::min(k, 3), v, k == 0 ? "dark_oak_slab[type=bottom]" : "dark_oak_planks");
                if (k > 0) {
                    p_.put(u, 3 + std::min(k, 3), v, "dark_oak_planks");
                }
            }
        }
        p_.put(r.mid_u(), 1, r.mid_v(), "dark_oak_pressure_plate[powered=false]");
        p_.put(r.u0 + 1, 1, r.v0 + 1, p_.facing("lectern", Side::right, "has_book=false,powered=false"));
        p_.put(r.mid_u(), 5, r.mid_v(), "lantern[hanging=true]");
        for (const auto& [a, b] : {std::pair{-34, 69}, {-14, 86}, {-30, 87}}) {
            if (p_.cover(cu_ + a, b) == Cover::free) {
                plant(p_, cu_ + a, b, Plant::cherry, rng_);
            }
        }
    }

    // A tunnel of roses down the left side.
    void rose_walk() {
        const int u = cu_ - 38;
        pave(p_, {u - 1, 22, u + 1, kHouseV - 2}, gravel_path(p_.world()));
        for (int v = 23; v <= kHouseV - 4; ++v) {
            const bool arch = v % 3 == 0;
            for (int a = -3; a <= 3; ++a) {
                const int k = std::abs(a);
                for (int h = 1; h <= 4; ++h) {
                    const bool shell = (k == 3 && h <= 3) || (k == 2 && h == 4) || (k < 2 && h == 4);
                    if (shell && (arch || unit_at(p_.seed(), u + a, h, v) < 0.55)) {
                        p_.put(u + a, h, v, arch && k == 3 && h == 1 ? "oak_log[axis=y]" : unit_at(p_.seed(), u + a, h + 9, v) < 0.35 ? "flowering_azalea_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                    }
                }
                if (k == 3) {
                    p_.mark(u + a, v, Cover::planted);
                }
            }
            if (v % 6 == 0) {
                p_.put(u, 4, v, "oak_log[axis=x]");
                p_.put(u, 3, v, "lantern[hanging=true]");
            }
        }
        pave(p_, {u, 19, cu_ - 11, 22}, gravel_path(p_.world()));
    }

    Plot p_;
    Rng rng_;
    int cu_;
    bool white_;
    BlockId rib_;
    Mix pane_;
};

}  // namespace
}  // namespace special

void build_botanical_garden(World& world, const Atlas& atlas, const Site& site) { special::BotanicalGarden(world, atlas, site).build(); }
