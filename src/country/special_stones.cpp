// A ring of standing stones in a round ditch, older than any road. Most visitors never notice that the grave mound beside
// it has a door, or where the passage behind that door leads.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kRingU = 25, kRingV = 37;
constexpr double kRing = 11.5;               // of the great stones
constexpr double kMoundU = 50, kMoundV = 50;
constexpr int kDeep = 9;                     // floor of the chamber below the grass

class StoneCircle {
public:
    StoneCircle(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "stone circle"), rng_(stream_seed(p_.seed(), "layout")), noise_(rng_.bits()), stones_(rng_.pick(9, 11)), dawn_(rng_.range(-2.0, -1.1)) {
        rock_ = world.mix({{"andesite", 4}, {"stone", 3}, {"tuff", 2}, {"mossy_cobblestone", 1}});
        blue_ = world.mix({{"cobbled_deepslate", 3}, {"tuff", 2}, {"deepslate[axis=y]", 1}});
    }

    void build() {
        land();
        great_ring();
        inner_stones();
        heel_stone();
        below();
        visitors();
        plant_rest(p_, 0.05, 0.35, 0.10);
        build_drive(p_, 40, 2.5, gravel_path(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    void land() {
        shape(p_, [&](double u, double v) {
            const double d = std::hypot(u - kRingU, v - kRingV), angle = std::atan2(v - kRingV, u - kRingU);
            // The bank and ditch are broken where the way in lies, towards the rising sun.
            const double gap = smoothstep(2.0, 3.6, std::abs(std::remainder(angle - dawn_, 2 * std::numbers::pi)) * d);
            const double ditch = -2.4 * (1 - smoothstep(0.4, 1.9, std::abs(d - 16.3))), bank = 2.3 * (1 - smoothstep(0.3, 2.4, std::abs(d - 19.6)));
            const double m = std::hypot((u - kMoundU) / 8.6, (v - kMoundV) / 8.6);
            const double mound = m < 1 ? 7.2 * std::sqrt(1 - m * m) : 0;
            return std::max(mound, (ditch + bank) * gap + 0.5 * (noise2(noise_, u / 11, v / 11) - 0.5));
        }, natural_slopes(p_), 4);
    }

    // A rough upright block standing at this place, turned by `angle`, a little slimmer at the top.
    void stone(double u, double v, double angle, double half_long, double half_thick, int h0, int h1, const Mix& mix, double lean = 0) {
        const int reach = static_cast<int>(half_long + half_thick + std::abs(lean) * (h1 - h0)) + 2;
        const double c = std::cos(angle), s = std::sin(angle);
        for (int h = h0; h <= h1; ++h) {
            const double t = static_cast<double>(h - h0) / std::max(1, h1 - h0), slim = 1 - 0.18 * t * t, off = lean * (h - h0);
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    const int cu = static_cast<int>(std::lround(u)) + a, cv = static_cast<int>(std::lround(v)) + b;
                    const double x = cu - u, y = cv - v, along = -x * s + y * c, out = x * c + y * s - off;
                    const double rough = 0.45 * (noise2(noise_ ^ 7, (cu + 3 * h) / 2.3, (cv - 2 * h) / 2.3) - 0.5);
                    if (std::abs(along) <= half_long * slim + rough && std::abs(out) <= half_thick * slim + rough) {
                        p_.put(cu, h, cv, mix);
                        if (h <= p_.top(cu, cv) + 1) {
                            p_.mark(cu, cv, Cover::built);
                        }
                    }
                }
            }
        }
    }

    void foot_light(double u, double v) {
        const int a = static_cast<int>(std::lround(u)), b = static_cast<int>(std::lround(v));
        if (p_.cover(a, b) == Cover::free) {
            p_.put(a, p_.top(a, b), b, "ochre_froglight[axis=y]");
            p_.mark(a, b, Cover::path);
        }
    }

    void great_ring() {
        const double step = 2 * std::numbers::pi / stones_;
        // A few have fallen, never two at the way in.
        std::vector<bool> down(static_cast<std::size_t>(stones_));
        for (int i = 2; i < stones_ - 2; ++i) {
            down[static_cast<std::size_t>(i)] = rng_.chance(0.22);
        }
        for (int i = 0; i < stones_; ++i) {
            const double a = dawn_ + (i + 0.5) * step, u = kRingU + std::cos(a) * kRing, v = kRingV + std::sin(a) * kRing;
            if (down[static_cast<std::size_t>(i)]) {
                // It lies where it fell, outwards.
                stone(kRingU + std::cos(a) * (kRing - 3), kRingV + std::sin(a) * (kRing - 3), a + std::numbers::pi / 2, 3.4, 1.4, 0, 2, rock_);
                continue;
            }
            stone(u, v, a, 1.7, 1.05, -1, 8, rock_);
            foot_light(kRingU + std::cos(a) * (kRing - 2.6), kRingV + std::sin(a) * (kRing - 2.6));
            if (!down[static_cast<std::size_t>((i + 1) % stones_)]) {
                // The lintel rests on this one and the next.
                const double b = a + step, mu = (std::cos(a) + std::cos(b)) / 2, mv = (std::sin(a) + std::sin(b)) / 2;
                stone(kRingU + mu * kRing, kRingV + mv * kRing, a + step / 2, kRing * std::sin(step / 2) + 0.9, 1.05, 9, 10, rock_);
            }
        }
    }

    void inner_stones() {
        // Three great gates in a horseshoe that opens towards the dawn.
        for (int i = -1; i <= 1; ++i) {
            const double a = dawn_ + std::numbers::pi + i * 1.15, u = kRingU + std::cos(a) * 5.6, v = kRingV + std::sin(a) * 5.6;
            const int tall = i == 0 ? 13 : 11;
            for (const double side : {-1.0, 1.0}) {
                stone(u - std::sin(a) * side * 1.9, v + std::cos(a) * side * 1.9, a, 1.0, 1.0, -1, tall, rock_);
            }
            stone(u, v, a, 3.2, 1.0, tall + 1, tall + 2, rock_);
        }
        for (int i = 0; i < 7; ++i) {
            const double a = dawn_ + 0.75 + i * 0.8;
            if (std::abs(std::remainder(a - dawn_ - std::numbers::pi, 2 * std::numbers::pi)) > 1.7) {
                stone(kRingU + std::cos(a) * 7.8, kRingV + std::sin(a) * 7.8, a, 0.6, 0.55, -1, rng_.pick(2, 4), blue_);
            }
        }
        // The flat stone in the middle, worn smooth. A little light comes up round its edge at night.
        const int u = static_cast<int>(kRingU), v = static_cast<int>(kRingV);
        p_.fill(u - 1, 0, v - 1, u + 1, 0, v + 1, "polished_tuff");
        p_.put(u, 0, v, "chiseled_tuff");
        for (const Side side : all_sides) {
            p_.put(u + 2 * du(side), 0, v + 2 * dv(side), "ochre_froglight[axis=y]");
        }
        p_.mark(Rect2{u - 2, v - 2, u + 2, v + 2}, Cover::path);
    }

    void heel_stone() { stone(kRingU + std::cos(dawn_) * 20.5, kRingV + std::sin(dawn_) * 20.5 + 1, dawn_ + 0.2, 1.2, 1.0, 0, 5, rock_, 0.12); }

    // The mound's door, a stair, a crooked passage, and a round chamber right under the flat stone.
    void below() {
        const Mix wall = w().mix({{"tuff_bricks", 3}, {"tuff", 2}, {"cobbled_deepslate", 2}, {"mossy_cobblestone", 1}});
        const int du0 = static_cast<int>(kMoundU), front = static_cast<int>(kMoundV) - 9;
        const auto tunnel = [&](int u, int h, int v, int tall) {
            // One cell of the way, three wide in both directions, lined with stone.
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    for (int k = 0; k <= tall + 1; ++k) {
                        const bool inner = std::abs(a) <= 1 && std::abs(b) <= 1 && k >= 1 && k <= tall;
                        const std::pair cell{std::pair{u + a, v + b}, h + k};
                        if (inner) {
                            open_.push_back(cell);
                        } else if (h + k < p_.top(u + a, v + b)) {
                            p_.put(u + a, h + k, v + b, wall);
                        }
                    }
                }
            }
        };
        std::vector<std::array<int, 3>> steps;
        for (int v = front; v <= front + 2; ++v) {
            tunnel(du0, 0, v, 3);
        }
        int h = 0, v = front + 3;
        for (; h > -kDeep; ++v) {
            --h;
            tunnel(du0, h, v, 4);
            steps.push_back({du0, h + 1, v});
        }
        for (int k = 0; k < 2; ++k) {
            tunnel(du0, h, v + k, 3);
        }
        const std::vector<P2> way = curve(std::vector<P2>{{kMoundU, v + 1.0}, {44, 53}, {38, 46}, {33, 42}, {kRingU + 3, kRingV + 1}});
        for (std::size_t i = 0; i < way.size(); i += 2) {
            tunnel(static_cast<int>(std::lround(way[i].u)), h, static_cast<int>(std::lround(way[i].v)), 3);
        }
        for (const auto& [cell, at] : open_) {
            p_.put(cell.first, at, cell.second, air);
        }
        for (const auto& [u, at, sv] : steps) {
            for (int a = -1; a <= 1; ++a) {
                p_.put(u + a, at, sv, p_.stairs("tuff_brick", Side::front));
            }
        }
        // The door itself: two uprights and a lintel, and dry walls on both sides.
        for (const int a : {-2, 2}) {
            p_.fill(du0 + a, 1, front - 1, du0 + a, 4, front - 1, rock_);
        }
        p_.fill(du0 - 3, 4, front - 1, du0 + 3, 5, front - 1, rock_);
        for (int a = -1; a <= 1; ++a) {
            for (int k = 1; k <= 3; ++k) {
                p_.put(du0 + a, k, front - 1, air);
            }
            p_.put(du0 + a, 0, front - 1, "tuff_bricks");
        }
        // The chamber: a dome of flat stones, with the sky of the people who built it on the ceiling.
        const double r = 6.2;
        for (int k = -1; k <= 7; ++k) {
            for (int b = -8; b <= 8; ++b) {
                for (int a = -8; a <= 8; ++a) {
                    const double d = std::hypot(a, b, std::max(0, k) * 1.05);
                    const int u = static_cast<int>(kRingU) + a, cv = static_cast<int>(kRingV) + b, at = -kDeep + 1 + k;
                    if (d > r + 1.2 || at > -2) {
                        continue;
                    }
                    if (k < 0) {
                        const double ring = std::hypot(a, b);
                        p_.put(u, at, cv, ring < 1.3 ? "chiseled_tuff_bricks" : static_cast<int>(ring) % 2 == 0 ? "polished_tuff" : "tuff_bricks");
                    } else if (d <= r) {
                        p_.put(u, at, cv, air);
                    } else if (!in_passage(u, at, cv)) {
                        const double roll = unit_at(noise_, a, k, b);
                        p_.put(u, at, cv, k >= 3 && roll < 0.13 ? Mix(p_.id("sea_lantern")) : k >= 3 ? Mix(p_.id("deepslate_tiles")) : wall);
                    }
                }
            }
        }
        const int cu = static_cast<int>(kRingU), cv = static_cast<int>(kRingV), floor = -kDeep + 1;
        for (int i = 0; i < 8; ++i) {
            const double a = dawn_ + i * std::numbers::pi / 4;
            const int u = static_cast<int>(std::lround(cu + std::cos(a) * 4.8)), sv = static_cast<int>(std::lround(cv + std::sin(a) * 4.8));
            if (!in_passage(u, floor, sv)) {
                p_.put(u, floor, sv, "chiseled_deepslate");
                p_.put(u, floor + 1, sv, "candle[candles=3,lit=true,waterlogged=false]");
            }
        }
        p_.put(cu, floor, cv, p_.facing("lectern", Side::right, "has_book=false,powered=false"));
        p_.put(cu - 2, floor, cv, p_.facing("chest", Side::right, "type=single,waterlogged=false"));
        p_.put(cu - 2, floor, cv + 1, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
        for (std::size_t i = 6; i < way.size(); i += 16) {
            // Lamps in the floor, for the visitors.
            p_.put(static_cast<int>(std::lround(way[i].u)), h, static_cast<int>(std::lround(way[i].v)), "ochre_froglight[axis=y]");
        }
        p_.put(du0, 0, front + 1, "ochre_froglight[axis=y]");
        pave_along(p_, curve(std::vector<P2>{{42, 18}, {48, 26}, {kMoundU, front - 2.0}}), 1.2, gravel_path(w()));
    }

    bool in_passage(int u, int h, int v) const { return std::ranges::find(open_, std::pair{std::pair{u, v}, h}) != open_.end(); }

    void visitors() {
        const Paving gravel = gravel_path(w());
        pave(p_, {38, 0, 42, 18}, gravel);
        car_park(p_, {44, 1, 58, 17}, 0.5, rng_, false);
        pave(p_, {42, 7, 44, 11}, gravel);
        // A hut with a model of the ring as it once was.
        Hall hut;
        hut.walls = {4, 3, 15, 11};
        hut.height = 4;
        hut.openings = {{Side::right, 3, 2}};
        build_hall(p_, hut, make_skin(w(), p_.climate() == Climate::dry ? "sandstone" : "dark"));
        p_.fill(7, 1, 5, 12, 1, 9, "spruce_slab[type=top]");
        for (int i = 0; i < 8; ++i) {
            const double a = i * std::numbers::pi / 4;
            p_.put(static_cast<int>(std::lround(9.5 + std::cos(a) * 2.2)), 2, static_cast<int>(std::lround(7 + std::sin(a) * 1.8)), "andesite_wall");
        }
        p_.put(5, 1, 10, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        p_.put(5, 1, 4, "bookshelf");
        p_.put(6, 1, 4, "barrel[facing=up,open=false]");
        pave(p_, {16, 5, 38, 8}, gravel);
        const double u = kRingU + std::cos(dawn_) * 22.5, v = kRingV + std::sin(dawn_) * 22.5;
        pave_along(p_, curve(std::vector<P2>{{(u + 30) / 2, 8}, {u, std::max(9.0, v - 2)}, {kRingU + std::cos(dawn_) * 15, kRingV + std::sin(dawn_) * 15}}), 1.3, gravel);
        bench(p_, 21, 10, Side::back, "spruce");
        lamp(p_, 36, 10, "spruce_fence", 2);
        lamp(p_, 18, 4, "spruce_fence", 2);
    }

    Plot p_;
    Rng rng_;
    std::uint64_t noise_;
    int stones_;
    double dawn_;  // the direction in which the ring opens
    Mix rock_, blue_;
    std::vector<std::pair<std::pair<int, int>, int>> open_;
};

}  // namespace
}  // namespace special

void build_stone_circle(World& world, const Atlas& atlas, const Site& site) { special::StoneCircle(world, atlas, site).build(); }
