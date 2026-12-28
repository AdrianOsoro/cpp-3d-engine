// A temple on a steep mountain between needles of rock: three long stairs, each to a higher terrace, with a pagoda at the
// top that can be climbed for the view. Behind the waterfall lives a hermit, if one looks.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kAxis = 93.5;            // the stairs climb along this line
constexpr int kFirst = 22, kSecond = 48, kThird = 70;  // heights of the terraces
constexpr int kStairs1 = 27, kStairs2 = 67, kStairs3 = 135;  // where each stair starts
constexpr int kEnd1 = kStairs1 + kFirst, kEnd2 = kStairs2 + kSecond - kFirst, kEnd3 = kStairs3 + kThird - kSecond;  // first row of each terrace
constexpr int kSummitBack = 176;
constexpr Rect2 kBastion{70, 70, 82, 95};  // the rock the water falls from, with the hermit's cave in it

struct TempleLook {
    std::string pillar, beam, roof, ridge, wall_wood, wood;  // roof and ridge are families with stairs and slabs
    Mix roof_fill, wall, stone;
    std::string stone_family, stone_wall;
    std::string_view cloth;
};

TempleLook choose_look(World& w, Rng& rng) {
    TempleLook l;
    const int roof = rng.pick(0, 3);
    static constexpr std::array kRoofs{"dark_prismarine", "deepslate_tile", "waxed_oxidized_cut_copper", "red_nether_brick"};
    static constexpr std::array kFills{"dark_prismarine", "deepslate_tiles", "waxed_oxidized_cut_copper", "red_nether_bricks"};
    l.roof = kRoofs[static_cast<std::size_t>(roof)];
    l.roof_fill = Mix(w.id(kFills[static_cast<std::size_t>(roof)]));
    l.ridge = roof == 3 ? "polished_blackstone" : rng.chance(0.5) ? "smooth_sandstone" : "polished_deepslate";
    const bool red = roof != 3 && rng.chance(0.75);
    l.pillar = red ? "stripped_mangrove_log[axis=y]" : "stripped_dark_oak_log[axis=y]";
    l.beam = red ? "mangrove" : "dark_oak";
    l.wood = red ? "mangrove" : "dark_oak";
    l.wall = w.mix({{"calcite", 4}, {"smooth_quartz", 3}, {"diorite", 1}});
    l.wall_wood = l.wood + "_planks";
    l.stone = w.mix({{"stone_bricks", 6}, {"andesite", 2}, {"mossy_stone_bricks", 1}, {"cracked_stone_bricks", 1}});
    l.stone_family = "stone_brick";
    l.stone_wall = "stone_brick_wall";
    static constexpr std::array kCloths{"yellow", "orange", "red", "light_blue", "white"};
    l.cloth = rng.of(kCloths);
    return l;
}

class Temple {
public:
    Temple(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "mountain temple"), rng_(stream_seed(p_.seed(), "layout")), look_(choose_look(world, rng_)), noise_(rng_.bits()) {}

    void build() {
        place_needles();
        shape(p_, [&](double u, double v) { return height(u, v); }, natural_slopes(p_), 2);
        court();
        great_stairs();
        first_terrace();
        second_terrace();
        summit();
        needle_shrine();
        waterfall();
        pines();
        plant_rest(p_, 0.12, 0.3, 0.08);
        build_drive(p_, 94, 3, stone_path(p_.world()));
    }

private:
    struct Needle {
        double u, v, radius;
        int top;
    };

    // ---- The mountain ----

    static double along(double v) {
        constexpr std::array<std::pair<double, double>, 8> kProfile{{{0, 0}, {kStairs1, 0}, {kEnd1, kFirst}, {kStairs2, kFirst}, {kEnd2, kSecond}, {kStairs3, kSecond}, {kEnd3, kThird}, {kSummitBack, kThird}}};
        for (std::size_t i = 1; i < kProfile.size(); ++i) {
            if (v < kProfile[i].first) {
                const auto [v0, h0] = kProfile[i - 1];
                const auto [v1, h1] = kProfile[i];
                return h0 + (h1 - h0) * (v - v0) / (v1 - v0);
            }
        }
        return kThird;
    }
    static double half_width(double v) {
        if (v < kStairs1) {
            return 44;
        }
        if (v < kEnd1) {
            return 8;
        }
        if (v < kStairs2) {
            return 26;
        }
        if (v < kEnd2) {
            return 8;
        }
        if (v < kStairs3) {
            return 41;
        }
        return v < kEnd3 ? 8 : 15;
    }

    double height(double u, double v) const {
        const double off = std::abs(u - kAxis), half = half_width(v);
        const double edge = std::min({u, v, p_.width() - u, p_.depth() - v});
        if (off <= half && v < kSummitBack) {
            return std::floor(along(v) + 1e-6);
        }
        // The flanks: how far a place is below the nearest level ground beside it.
        double h = 0;
        for (double at = 6; at < kSummitBack; at += 6) {
            const double away = std::hypot(std::max(0.0, off - half_width(at)), v - at);
            const double wobble = 1 + 0.5 * (fbm2(noise_, u / 17, v / 17, 3) - 0.5);
            h = std::max(h, along(at) - (away < 7 ? away * 1.5 : 10.5 + (away - 7) * 0.85) * wobble);
        }
        h += 9 * (fbm2(noise_ ^ 2, u / 12, v / 12, 3) - 0.45) * smoothstep(0, 12, h);
        // Broken into ledges with cliffs between them, of a height that varies from place to place.
        const double ledge = 7 + 5 * noise2(noise_ ^ 4, u / 25, v / 25), in_ledge = h / ledge - std::floor(h / ledge);
        h = lerp(h, (std::floor(h / ledge) + smoothstep(0.55, 0.85, in_ledge)) * ledge, 0.85 * smoothstep(3, 10, h));
        for (const Needle& n : needles_) {
            const double d = std::hypot(u - n.u, v - n.v) * (1 + 0.45 * (noise2(noise_ ^ 7, u / 5, v / 5) - 0.5));
            h = std::max(h, n.top * (1 - smoothstep(n.radius, n.radius * 2.3 + 2, d)) + (d < n.radius ? 0 : -1));
        }
        if (u > kBastion.u0 && u < kBastion.u1 + 1 && v > kBastion.v0 && v < kBastion.v1 + 1) {
            h = std::max(h, kSecond - 1 - 4 * noise2(noise_ ^ 3, u / 3, v / 5));
        }
        return h * smoothstep(0, 15, edge);
    }

    void place_needles() {
        for (int tries = 0; tries < 400 && needles_.size() < 13; ++tries) {
            Needle n{rng_.range(20, 168), rng_.range(34, 168), rng_.range(4.0, 6.5), 0};
            n.top = static_cast<int>(along(n.v) * rng_.range(0.45, 1.0)) + rng_.pick(12, 26);
            bool free = true;
            for (double v = n.v - 16; v <= n.v + 16; v += 4) {
                free &= std::abs(n.u - kAxis) > half_width(v) + 2.3 * n.radius + 5;
            }
            for (const Needle& other : needles_) {
                free &= std::hypot(n.u - other.u, n.v - other.v) > 21;
            }
            if (free) {
                needles_.push_back(n);
            }
        }
        // The one nearest to the second terrace carries a shrine, and is made level with it.
        double least = 1e9;
        for (std::size_t i = 0; i < needles_.size(); ++i) {
            const double away = std::abs(needles_[i].u - kAxis) + 2 * std::abs(needles_[i].v - 108);
            if (needles_[i].v > 97 && needles_[i].v < 124 && away < least) {
                least = away;
                shrine_ = i;
            }
        }
        if (shrine_) {
            needles_[*shrine_].top = kSecond + 3;
            needles_[*shrine_].radius = 6.5;
        }
    }

    void pines() {
        Rng rng(noise_ ^ 0x99);
        for (int i = 0; i < 420; ++i) {
            const int u = rng.pick(8, p_.width() - 9), v = rng.pick(30, p_.depth() - 9), h = p_.top(u, v);
            if (h < 5 || std::abs(u - kAxis) < 13 || !p_.all_free({u - 1, v - 1, u + 1, v + 1}) || p_.get(u, h + 1, v) != air || p_.get(u, h + 6, v) != air) {
                continue;
            }
            const int low = std::min({p_.top(u - 1, v), p_.top(u + 1, v), p_.top(u, v - 1), p_.top(u, v + 1)});
            if (h - low > 3) {
                continue;
            }
            p_.put(u, h, v, "coarse_dirt");
            if (rng.chance(0.35)) {
                leaning_pine(u, v, rng);
            } else {
                plant(p_, u, v, p_.climate() == Climate::dry ? Plant::acacia : rng.chance(0.5) ? Plant::spruce : rng.chance(0.3) && h < 55 ? Plant::cherry : Plant::bush, rng);
            }
        }
    }

    // A crooked trunk with flat clouds of needles.
    void leaning_pine(int u, int v, Rng& rng) {
        const BlockId log = p_.id("spruce_log[axis=y]"), leaf = p_.id("spruce_leaves[persistent=true]");
        const double angle = rng.range(0, 6.28);
        const int tall = rng.pick(5, 9), h = p_.top(u, v) + 1;
        double au = u, av = v;
        p_.mark(u, v, Cover::planted);
        for (int k = 0; k < tall; ++k) {
            const int bu = static_cast<int>(std::lround(au)), bv = static_cast<int>(std::lround(av));
            p_.put(bu, h + k, bv, log);
            au += std::cos(angle) * (k < 3 ? 0.55 : 0.15);
            av += std::sin(angle) * (k < 3 ? 0.55 : 0.15);
            const int nu = static_cast<int>(std::lround(au)), nv = static_cast<int>(std::lround(av));
            if (k + 1 < tall) {
                p_.put(nu, h + k, bv, log);
                p_.put(nu, h + k, nv, log);
            }
            if (k == tall / 2 || k == tall - 1) {
                const double r = k == tall - 1 ? 2.3 : 2.9, side = k == tall - 1 ? 0 : 1.4;
                for (int b = -4; b <= 4; ++b) {
                    for (int a = -4; a <= 4; ++a) {
                        if (std::hypot(a + side * std::cos(angle * 2), b + side * std::sin(angle * 2)) <= r) {
                            p_.put_if_air(nu + a, h + k + 1, nv + b, leaf);
                        }
                    }
                }
            }
        }
    }

    // ---- Roofs ----

    // A roof with a hollow curve whose corners turn up. `out` is how far it reaches beyond the walls' outer faces; the
    // eaves start at height h. Stops after `courses` rings, leaving a level place for what stands on top. Returns the
    // height above its last ring.
    int swept_roof(const Rect2& walls, int h, int out, int courses, bool closed) {
        const Rect2 e{walls.u0 - out, walls.v0 - out, walls.u1 + out, walls.v1 + out};
        const int rings = std::min(courses, (std::min(e.width(), e.depth()) + 1) / 2);
        // Heights in half blocks, ring by ring: flat at the eaves, steep near the ridge.
        const auto halves = [](int t) { return t <= 2 ? 1 + t : 3 + (t - 2) * 2 - (t < 5 ? 0 : 0); };
        for (int v = e.v0; v <= e.v1; ++v) {
            for (int u = e.u0; u <= e.u1; ++u) {
                const int in_u = std::min(u - e.u0, e.u1 - u), in_v = std::min(v - e.v0, e.v1 - v), t = std::min(in_u, in_v);
                if (t >= rings) {
                    continue;
                }
                int q = halves(t);
                const bool hip = in_u == in_v;
                if (t <= 1) {
                    const int from_corner = std::max(in_u, in_v);
                    q += from_corner <= 1 ? 2 : from_corner <= 3 ? 1 : 0;
                }
                const Side up = in_v <= in_u ? (v - e.v0 <= e.v1 - v ? Side::back : Side::front) : (u - e.u0 <= e.u1 - u ? Side::right : Side::left);
                const std::string& family = hip || t == 0 ? look_.ridge : look_.roof;
                const int block = h + (q - 1) / 2;
                if (q % 2 == 1) {
                    p_.put(u, block, v, family + "_slab[type=bottom]");
                    if (t > 1) {
                        p_.put_if_air(u, block - 1, v, look_.roof_fill);
                    }
                } else if (t > 2 && !hip) {
                    p_.put(u, block, v, p_.stairs(family, up));
                } else {
                    p_.put(u, block, v, family + "_slab[type=double]");
                }
            }
        }
        const int top = h + (halves(rings - 1) - 1) / 2 + 1;
        if (closed) {
            // The ridge, with raised ends.
            const bool along_u = e.width() >= e.depth();
            const int from = along_u ? e.u0 + rings - 1 : e.v0 + rings - 1, to = along_u ? e.u1 - rings + 1 : e.v1 - rings + 1;
            for (int i = from; i <= to; ++i) {
                for (int k = 0; k <= (std::min(e.width(), e.depth()) % 2 == 0 ? 1 : 0); ++k) {
                    const int u = along_u ? i : e.u0 + rings - 1 + k, v = along_u ? e.v0 + rings - 1 + k : i;
                    p_.put(u, top, v, look_.ridge + (i <= from + 1 || i >= to - 1 ? "_slab[type=double]" : "_slab[type=bottom]"));
                    if (i == from || i == to) {
                        p_.put(u, top + 1, v, look_.ridge + "_slab[type=bottom]");
                    }
                }
            }
        }
        return top;
    }

    // Posts, beams and brackets round a rectangle.
    void colonnade(const Rect2& r, int h, int tall, int every) {
        const auto post = [&](int u, int v) {
            p_.put(u, h, v, look_.stone);
            for (int k = 1; k < tall; ++k) {
                p_.put(u, h + k, v, std::string_view(look_.pillar));
            }
        };
        const auto spread = [&](int from, int to, auto&& each) {
            // An odd number of openings, so that no post stands in the middle.
            const int many = std::max(1, static_cast<int>(std::lround(static_cast<double>(to - from) / every))) | 1;
            for (int i = 0; i <= many; ++i) {
                each(from + static_cast<int>(std::lround(static_cast<double>(i) * (to - from) / many)));
            }
        };
        for (int u = r.u0; u <= r.u1; ++u) {
            for (const int v : {r.v0, r.v1}) {
                p_.put(u, h + tall, v, p_.axis("stripped_" + look_.wood + "_log", true));
                p_.put_if_air(u, h + tall - 1, v, look_.beam + "_slab[type=top]");
            }
        }
        for (int v = r.v0; v <= r.v1; ++v) {
            for (const int u : {r.u0, r.u1}) {
                p_.put(u, h + tall, v, p_.axis("stripped_" + look_.wood + "_log", false));
                p_.put_if_air(u, h + tall - 1, v, look_.beam + "_slab[type=top]");
            }
        }
        spread(r.u0, r.u1, [&](int u) {
            post(u, r.v0);
            post(u, r.v1);
        });
        spread(r.v0, r.v1, [&](int v) {
            post(r.u0, v);
            post(r.u1, v);
        });
    }

    // Walls of white plaster between dark posts, with lattice windows. `door(u, v)` says where one can walk through.
    template <typename Door>
    void screen_walls(const Rect2& r, int h, int tall, int every, int door_tall, Door door) {
        const std::string lattice = look_.wood + "_trapdoor", panes = "white_stained_glass_pane";
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const bool rim_u = u == r.u0 || u == r.u1, rim_v = v == r.v0 || v == r.v1;
                if (!rim_u && !rim_v) {
                    continue;
                }
                const int i = rim_v ? u - r.u0 : v - r.v0, length = rim_v ? r.width() : r.depth();
                const int to_post = std::min(i, length - 1 - i) % every;
                const bool post = (rim_u && rim_v) || to_post == 0;
                for (int k = 0; k < tall; ++k) {
                    if (k < door_tall && door(u, v)) {
                        p_.put(u, h + k, v, air);
                    } else if (post) {
                        p_.put(u, h + k, v, std::string_view(look_.pillar));
                    } else if (k == 0) {
                        p_.put(u, h + k, v, look_.wall_wood);
                    } else if ((k == 1 || k == 2 || (k > 5 && k > tall - 4 && k < tall - 1)) && to_post >= 2) {
                        p_.put(u, h + k, v, panes);
                    } else {
                        p_.put(u, h + k, v, k == 4 || k == tall - 1 ? Mix(p_.id(look_.wall_wood)) : look_.wall);
                    }
                }
            }
        }
    }

    void platform(const Rect2& r, int from, int to) {
        for (int h = from; h <= to; ++h) {
            p_.fill(r.u0, h, r.v0, r.u1, h, r.v1, look_.stone);
        }
        for (int u = r.u0; u <= r.u1; ++u) {
            for (int v = r.v0; v <= r.v1; ++v) {
                const bool rim = u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1;
                p_.put(u, to, v, rim ? "chiseled_stone_bricks" : "smooth_stone");
            }
        }
        p_.mark(r, Cover::built);
    }

    // A small house for one room or more, with swept eaves. Its door is in the middle of the side it faces.
    void small_house(const Rect2& r, int ground, Side faces, const std::vector<Room>& rooms) {
        const bool along_u = r.width() >= r.depth();
        platform(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, ground, ground);
        const int length = along_u ? r.width() : r.depth(), many = static_cast<int>(rooms.size());
        const auto cut = [&](int i) { return static_cast<int>(std::lround(static_cast<double>(i) * (length - 1) / many)); };
        const auto is_door = [&](int u, int v) {
            const bool face = faces == Side::front ? v == r.v0 : faces == Side::back ? v == r.v1 : faces == Side::left ? u == r.u0 : u == r.u1;
            const int i = along_u ? u - r.u0 : v - r.v0;
            for (int k = 0; face && k < many; ++k) {
                if (i == (cut(k) + cut(k + 1)) / 2) {
                    return true;
                }
            }
            return false;
        };
        p_.clear(r.u0, ground + 1, r.v0, r.u1, ground + 7, r.v1);
        screen_walls(r, ground + 1, 5, 4, 2, is_door);
        for (int k = 1; k < many; ++k) {
            const int at = cut(k);
            for (int j = 1; j < (along_u ? r.depth() : r.width()) - 1; ++j) {
                for (int h = 1; h <= 5; ++h) {
                    p_.put(along_u ? r.u0 + at : r.u0 + j, ground + h, along_u ? r.v0 + j : r.v0 + at, h == 1 ? Mix(p_.id(look_.wall_wood)) : look_.wall);
                }
            }
        }
        p_.fill(r.u0 + 1, ground, r.v0 + 1, r.u1 - 1, ground, r.v1 - 1, look_.wall_wood);
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                p_.put(u, ground + 6, v, look_.wall_wood);
            }
        }
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                if (is_door(u, v)) {
                    p_.door(u, ground + 1, v, across(faces), look_.wood);
                    p_.put_if_air(u + du(faces), ground + 4, v + dv(faces), p_.facing("wall_torch", faces));
                }
            }
        }
        swept_roof(r, ground + 6, 2, 100, true);
        p_.fill(r.u0 + 1, ground + 6, r.v0 + 1, r.u1 - 1, ground + 6, r.v1 - 1, look_.wall_wood);
        for (int k = 0; k < many; ++k) {
            const int a = cut(k) + 1, b = cut(k + 1) - 1;
            const Rect2 area = along_u ? Rect2{r.u0 + a, r.v0 + 1, r.u0 + b, r.v1 - 1} : Rect2{r.u0 + 1, r.v0 + a, r.u1 - 1, r.v0 + b};
            furnish(p_, area, ground + 1, ground + 6, rooms[static_cast<std::size_t>(k)], look_.wood, rng_);
        }
    }

    // A square roof on posts.
    void pavilion(int cu, int cv, int half, int ground, int tall) {
        const Rect2 r{cu - half, cv - half, cu + half, cv + half};
        platform(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, ground, ground);
        p_.clear(r.u0 - 1, ground + 1, r.v0 - 1, r.u1 + 1, ground + tall + 2, r.v1 + 1);
        colonnade(r, ground + 1, tall, 2 * half);
        const int top = swept_roof(r, ground + tall + 2, 2, 100, false);
        p_.put(cu, top, cv, look_.ridge + "_slab[type=double]");
        p_.put(cu, top + 1, cv, "gold_block");
        p_.put(cu, top + 2, cv, "end_rod[facing=up]");
    }

    // ---- From the road to the first stair ----

    void court() {
        const Paving stone = stone_path(w());
        pave(p_, {86, 0, 101, kStairs1 - 1}, stone);
        pave(p_, {62, 12, 86, 17}, stone);
        car_park(p_, {10, 6, 61, 22}, 0.55, rng_);
        gate(9);
        // A tea house for those who wait below.
        small_house({114, 9, 132, 19}, 0, Side::left, {Room::kitchen});
        pave(p_, {101, 12, 112, 16}, stone);
        for (const int v : {8, 20}) {
            parasol(p_, 108, v == 8 ? 7 : 22, look_.cloth);
        }
        small_house({114, 9, 132, 19}, 0, Side::left, {Room::dining});
        for (const int u : {84, 103}) {
            guardian(u, 24);
            stone_lamp(u, 4, 0);
            stone_lamp(u, 18, 0);
        }
        for (int u = 24; u <= 60; u += 12) {
            lamp(p_, u, 24);
        }
        plant(p_, 74, 22, Plant::cherry, rng_);
        plant(p_, 74, 7, Plant::cherry, rng_);
        plant(p_, 106, 27, Plant::cherry, rng_);
        bench(p_, 82, 8, Side::right, look_.wood);
        bench(p_, 82, 21, Side::right, look_.wood);
    }

    void stone_lamp(int u, int v, int ground) {
        p_.put(u, ground + 1, v, look_.stone_wall);
        p_.put(u, ground + 2, v, "lantern[hanging=false]");
        p_.put(u, ground + 3, v, look_.stone_family + "_slab[type=bottom]");
        p_.mark(u, v, Cover::built);
    }

    // A stone beast on a block, looking down the road.
    void guardian(int u, int v) {
        const int h = p_.top(u, v);
        p_.fill(u - 1, h + 1, v - 1, u + 1, h + 1, v + 2, "polished_andesite");
        p_.fill(u, h + 2, v, u, h + 2, v + 1, "stone_bricks");
        p_.put(u, h + 2, v + 2, p_.stairs("stone_brick", Side::front));
        p_.put(u, h + 3, v, "stone_bricks");
        p_.put(u, h + 3, v + 1, p_.stairs("stone_brick", Side::front));
        p_.put(u, h + 4, v, "chiseled_stone_bricks");
        p_.put(u, h + 4, v - 1, p_.stairs("stone_brick", Side::back, true));
        p_.put(u, h + 2, v - 1, "stone_brick_wall");
        p_.mark(Rect2{u - 1, v - 1, u + 1, v + 2}, Cover::built);
    }

    // Three openings under three roofs, the middle one higher.
    void gate(int v) {
        for (const int u : {83, 89, 98, 104}) {
            const bool inner = u == 89 || u == 98;
            const int tall = inner ? 10 : 7;
            p_.fill(u - 1, 1, v - 1, u + 1, 1, v + 1, look_.stone);
            for (int h = 1; h <= tall; ++h) {
                p_.put(u, h, v, h == 1 ? look_.stone : Mix(p_.id(look_.pillar)));
            }
            p_.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::built);
        }
        const auto beam = [&](int u0, int u1, int h) {
            for (int u = u0; u <= u1; ++u) {
                p_.put(u, h, v, p_.axis("stripped_" + look_.wood + "_log", true));
                p_.put(u, h + 1, v, (u + v) % 2 == 0 ? "gold_block" : look_.wall_wood);
                p_.put(u, h + 2, v, p_.axis("stripped_" + look_.wood + "_log", true));
            }
            const Rect2 r{u0, v, u1, v};
            const int top = swept_roof(r, h + 3, 2, 3, true);
            (void)top;
        };
        beam(82, 89, 5);
        beam(98, 105, 5);
        beam(88, 99, 8);
        for (const int u : {91, 96}) {
            p_.put(u, 7, v, "lantern[hanging=true]");
        }
    }

    // ---- Stairs ----

    void great_stairs() {
        const auto climb = [&](int from, int h, int count) {
            steps_up(p_, 90, h, from, Side::back, count, 8, look_.stone_family, look_.stone);
            for (const int u : {89, 98}) {
                for (int i = -1; i <= count; ++i) {
                    const int v = from + i, at = h + 1 + std::clamp(i, 0, count - 1);
                    for (int k = p_.top(u, v) + 1; k <= at; ++k) {
                        p_.put(u, k, v, look_.stone);
                    }
                    const bool post = i == -1 || i == count || i % 6 == 2;
                    p_.put(u, at + 1, v, post ? "chiseled_stone_bricks" : look_.stone_wall);
                    p_.put(u, at + 2, v, post ? "lantern[hanging=false]" : "air");
                    p_.mark(u, v, Cover::built);
                }
            }
        };
        climb(kStairs1, 0, kFirst);
        climb(kStairs2, kFirst, kSecond - kFirst);
        climb(kStairs3, kSecond, kThird - kSecond);
    }

    void rail(int u0, int v0, int u1, int v1, int h) {
        for (int v = std::min(v0, v1); v <= std::max(v0, v1); ++v) {
            for (int u = std::min(u0, u1); u <= std::max(u0, u1); ++u) {
                if (p_.cover(u, v) != Cover::built && p_.top(u, v) == h) {
                    p_.put_if_air(u, h + 1, v, (u + v) % 7 == 0 ? "chiseled_stone_bricks" : look_.stone_wall);
                    p_.put_if_air(u, h + 2, v, (u + v) % 14 == 0 ? "lantern[hanging=false]" : "air");
                    p_.mark(u, v, Cover::built);
                }
            }
        }
    }

    // ---- The first terrace: a pond under the fall, and the bell ----

    void first_terrace() {
        const Paving stone = stone_path(w());
        pave(p_, {87, kEnd1, 100, kStairs2 - 1}, stone);
        pave(p_, {100, 55, 104, 60}, stone);
        pave(p_, {84, 55, 87, 59}, stone);
        pavilion(109, 57, 4, kFirst, 6);
        bell(109, 57, kFirst + 7);
        rail(68, kEnd1, 88, kEnd1, kFirst);
        rail(99, kEnd1, 119, kEnd1, kFirst);
        // The pond lies against the cliff.
        const BlockId water = p_.id("water[level=0]");
        for (int v = 56; v <= 69; ++v) {
            for (int u = 69; u <= 84; ++u) {
                if (v >= kStairs2) {
                    p_.set_top(u, v, kFirst, look_.stone, look_.stone);
                }
                const double d = std::hypot((u - 76.0) / 7.0, (v - 65.5) / 8.0);
                if (p_.top(u, v) == kFirst && d < 1.0 + 0.2 * noise2(noise_ ^ 12, u / 3.0, v / 3.0)) {
                    p_.put(u, kFirst - 2, v, "gravel");
                    p_.put(u, kFirst - 1, v, water);
                    p_.put(u, kFirst, v, water);
                    p_.mark(u, v, Cover::water);
                } else if (p_.top(u, v) == kFirst && d < 1.25 && p_.cover(u, v) == Cover::free && unit_at(noise_, u, 5, v) < 0.5) {
                    p_.put(u, kFirst + 1, v, unit_at(noise_, u, 6, v) < 0.5 ? "mossy_cobblestone" : "moss_carpet");
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        // Stepping stones to the cliff, a little to one side of the falling water.
        for (int v = 56; v <= 69; ++v) {
            for (const int u : {80, 81}) {
                if (p_.cover(u, v) == Cover::water) {
                    p_.put(u, kFirst, v, v % 3 == 1 ? "mossy_cobblestone" : "cobblestone");
                    p_.put(u, kFirst - 1, v, "cobblestone");
                    p_.put(u, kFirst + 1, v, air);
                }
                p_.mark(u, v, Cover::path);
            }
        }
        for (const auto& [u, v] : {std::pair{71, 60}, {73, 58}, {79, 58}}) {
            if (p_.cover(u, v) == Cover::water) {
                p_.put(u, kFirst + 1, v, "lily_pad");
            }
        }
        plant(p_, 71, 53, Plant::cherry, rng_);
        plant(p_, 115, 64, Plant::cherry, rng_);
        bench(p_, 78, 53, Side::back, look_.wood);
        stone_lamp(86, 61, kFirst);
        stone_lamp(101, 61, kFirst);
    }

    void bell(int u, int v, int ceiling) {
        p_.put(u, ceiling - 1, v, "iron_chain[axis=y]");
        p_.put(u, ceiling - 2, v, "waxed_cut_copper");
        for (int h = ceiling - 5; h <= ceiling - 3; ++h) {
            ring(p_, u, v, h == ceiling - 3 ? -1 : 0.9, 1.5, h, h, Mix(p_.id(h == ceiling - 5 ? "waxed_cut_copper" : "waxed_copper_block")));
        }
        // The beam that strikes it hangs beside it.
        p_.put(u - 3, ceiling - 4, v, p_.axis("stripped_spruce_log", true));
        p_.put(u - 2, ceiling - 4, v, p_.axis("stripped_spruce_log", true));
        for (int h = ceiling - 3; h < ceiling; ++h) {
            p_.put(u - 3, h, v, "iron_chain[axis=y]");
        }
    }

    // ---- The second terrace: the great hall ----

    void second_terrace() {
        const Paving stone = stone_path(w());
        pave(p_, {53, kEnd2, 134, kStairs3 - 1}, stone);
        const Rect2 base{71, 104, 116, 128};
        platform(base, kSecond, kSecond + 2);
        steps_up(p_, 88, kSecond, 102, Side::back, 2, 12, look_.stone_family, look_.stone);
        steps_up(p_, 91, kSecond, 130, Side::front, 2, 6, look_.stone_family, look_.stone);
        const int floor = kSecond + 2;
        const Rect2 posts{73, 106, 114, 126}, walls{77, 110, 110, 123};
        p_.clear(base.u0, floor + 1, base.v0, base.u1, floor + 30, base.v1);
        const auto door = [&](int u, int v) { return (v == walls.v0 && u >= 91 && u <= 96) || (v == walls.v1 && (u == 80 || u == 81 || u == 106 || u == 107)); };
        screen_walls(walls, floor + 1, 17, 4, 5, door);
        colonnade(posts, floor + 1, 6, 5);
        swept_roof(posts, floor + 8, 2, 6, false);
        for (int v = walls.v0; v <= walls.v1; ++v) {
            for (int u = walls.u0; u <= walls.u1; ++u) {
                p_.put(u, floor + 18, v, look_.wall_wood);
            }
        }
        swept_roof(walls, floor + 18, 3, 100, true);
        great_hall(walls, floor);

        small_house({56, 105, 65, 128}, kSecond, Side::right, {Room::bedroom, Room::bedroom, Room::study});
        small_house({122, 105, 131, 128}, kSecond, Side::left, {Room::library, Room::dining, Room::kitchen});
        // Incense before the hall.
        disc(p_, 93.5, 98.5, 2.3, kSecond + 1, look_.stone);
        ring(p_, 93.5, 98.5, 0.9, 1.6, kSecond + 2, kSecond + 2, Mix(p_.id("waxed_cut_copper")));
        for (const auto& [u, v] : {std::pair{93, 98}, {94, 99}}) {
            p_.put(u, kSecond + 2, v, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
        }
        p_.mark(Rect2{91, 96, 96, 101}, Cover::built);
        rail(53, kEnd2, 88, kEnd2, kSecond);
        rail(53, kStairs3 - 1, 88, kStairs3 - 1, kSecond);
        rail(99, kStairs3 - 1, 134, kStairs3 - 1, kSecond);
        rail(99, kEnd2, 134, kEnd2, kSecond);
        rail(53, kEnd2, 53, kStairs3 - 1, kSecond);
        rail(134, kEnd2, 134, kStairs3 - 1, kSecond);
        for (const int u : {60, 127}) {
            p_.fill(u - 1, kSecond, 97, u + 1, kSecond, 99, "podzol[snowy=false]");
            p_.mark(Rect2{u - 1, 97, u + 1, 99}, Cover::free);
            plant(p_, u, 98, Plant::cherry, rng_);
        }
    }

    void great_hall(const Rect2& r, int floor) {
        p_.fill(r.u0 + 1, floor, r.v0 + 1, r.u1 - 1, floor, r.v1 - 1, "dark_oak_planks");
        const std::string cloth(look_.cloth);
        // A runner from the door to the altar.
        p_.fill(92, floor, r.v0, 95, floor, r.v1 - 4, "red_wool");
        for (int u = r.u0 + 4; u <= r.u1 - 4; u += 5) {
            if (u >= 91 && u <= 96) {
                continue;
            }
            for (const int v : {r.v0 + 3, r.v1 - 3}) {
                p_.put(u, floor + 1, v, "chiseled_stone_bricks");
                for (int h = 2; h <= 17; ++h) {
                    p_.put(u, floor + h, v, std::string_view(look_.pillar));
                }
                p_.put(u, floor + 5, v - 1, p_.facing(cloth + "_wall_banner", Side::front));
            }
            hang_lamp(p_, u + 2, floor + 18, r.mid_v(), 10);
        }
        for (int v = r.v0 + 3; v <= r.v1 - 3; v += r.v1 - r.v0 - 6) {
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                p_.put(u, floor + 17, v, p_.axis("stripped_" + look_.wood + "_log", true));
            }
        }
        // Mats in rows.
        for (int v = r.v0 + 5; v <= r.v1 - 6; v += 2) {
            for (int u = r.u0 + 4; u <= r.u1 - 4; u += 2) {
                if (u < 91 || u > 96) {
                    p_.put_if_air(u, floor + 1, v, cloth + "_carpet");
                }
            }
        }
        // The altar: a golden sun in a dark ring on the back wall, over steps full of candles.
        const int back = r.v1;
        for (int h = -6; h <= 6; ++h) {
            for (int a = -6; a <= 6; ++a) {
                const double d = std::hypot(a + (a < 0 ? 0.5 : -0.5), h);
                const int u = 94 + a - (a > 0 ? 1 : 0);
                if (d < 5.6) {
                    p_.put(u, floor + 10 + h, back - 1, d < 1.6 ? "ochre_froglight[axis=y]" : d < 3.6 ? "gold_block" : d < 4.6 ? "waxed_cut_copper" : "polished_blackstone");
                }
            }
        }
        for (int step = 0; step < 3; ++step) {
            for (int u = 89 + step; u <= 98 - step; ++u) {
                p_.put(u, floor + 1 + step, back - 3 + step, "polished_blackstone_bricks");
                for (int h = 1; h <= step; ++h) {
                    p_.put(u, floor + h, back - 3 + step, "polished_blackstone_bricks");
                }
                if (u % 2 == step % 2) {
                    p_.put(u, floor + 2 + step, back - 3 + step, "white_candle[candles=3,lit=true,waterlogged=false]");
                } else if (step == 0 && u % 4 == 1) {
                    p_.put(u, floor + 2, back - 3, "potted_oxeye_daisy");
                }
            }
        }
        // A drum and a gong on either side.
        for (const int u : {86, 101}) {
            p_.put(u, floor + 1, back - 2, "spruce_fence");
            p_.put(u, floor + 2, back - 2, u == 86 ? "note_block[instrument=basedrum,note=0,powered=false]" : "waxed_copper_block");
        }
    }

    // ---- The top: a pagoda of five floors ----

    void summit() {
        pave(p_, {79, kEnd3, 108, kSummitBack - 1}, stone_path(w()));
        rail(78, kEnd3, 88, kEnd3, kThird);
        rail(99, kEnd3, 109, kEnd3, kThird);
        rail(78, kEnd3, 78, kSummitBack - 1, kThird);
        rail(109, kEnd3, 109, kSummitBack - 1, kThird);
        rail(78, kSummitBack - 1, 109, kSummitBack - 1, kThird);
        constexpr int kStorey = 6, kTiers = 5;
        constexpr int kMidV = 167;
        platform({86, kMidV - 7, 101, kMidV + 8}, kThird, kThird + 1);
        steps_up(p_, 92, kThird, kMidV - 8, Side::back, 1, 4, look_.stone_family, look_.stone);
        double turned = 0.55;  // how far round the walls the stair has come, in turns
        for (int tier = 0; tier < kTiers; ++tier) {
            const int half = 6 - tier / 2, floor = kThird + 1 + tier * kStorey, next = tier + 1 < kTiers ? 6 - (tier + 1) / 2 : 0;
            const Rect2 r{94 - half, kMidV + 1 - half, 93 + half, kMidV + half};
            const bool open = tier + 1 == kTiers;
            p_.clear(r.u0, floor + 1, r.v0, r.u1, floor + kStorey, r.v1);
            const auto way = [&](int u, int v) { return tier == 0 && v == r.v0 && (u == 93 || u == 94); };
            if (open) {
                colonnade(r, floor + 1, kStorey - 2, 2 * half - 1);
                for (int u = r.u0; u <= r.u1; ++u) {
                    for (int v = r.v0; v <= r.v1; ++v) {
                        if (u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1) {
                            p_.put_if_air(u, floor + 1, v, look_.wood + "_fence");
                        }
                    }
                }
            } else {
                screen_walls(r, floor + 1, kStorey - 1, half, 3, way);
            }
            swept_roof(r, floor + kStorey - 1, 2, open ? 100 : 2 + half - next, false);
            for (int v = r.v0 + (open ? 0 : 1); v <= r.v1 - (open ? 0 : 1) && !open; ++v) {
                for (int u = r.u0 + 1; u <= r.u1 - 1; ++u) {
                    p_.put(u, floor + kStorey, v, look_.wall_wood);
                }
            }
            p_.put(93, floor + kStorey - 1, kMidV, "lantern[hanging=true]");
            if (!open) {
                turned = ring_stair(p_, r.inset(1 + half - next), floor, kStorey, turned, look_.beam + "_slab") + 0.1;
            }
            if (tier == 0) {
                p_.put(93, floor + 1, kMidV, "gold_block");
                p_.put(94, floor + 1, kMidV, "gold_block");
                p_.put(93, floor + 2, kMidV, "candle[candles=4,lit=true,waterlogged=false]");
                p_.put(94, floor + 2, kMidV, "decorated_pot[cracked=false,facing=north,waterlogged=false]");
            } else if (!open) {
                p_.put(93, floor + 1, kMidV + 1, tier % 2 == 0 ? "bookshelf" : "chiseled_bookshelf[facing=north]");
                p_.put(94, floor + 1, kMidV, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
            } else {
                // What the climb was for: the view, and a book in which everyone writes their name.
                p_.put(94, floor + 1, kMidV + 1, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
            }
            if (open) {
                const int top = floor + kStorey - 1 + 6;
                for (int h = top - 2; h <= top + 4; ++h) {
                    for (const auto& [u, v] : {std::pair{93, kMidV}, {94, kMidV}, {93, kMidV + 1}, {94, kMidV + 1}}) {
                        if (h <= top || (u == 93 && v == kMidV)) {
                            p_.put(u, h, v, h % 2 == 0 ? "gold_block" : "waxed_cut_copper");
                        }
                    }
                }
                p_.put(93, top + 5, kMidV, "end_rod[facing=up]");
            }
        }
        for (const auto& [u, v] : {std::pair{81, 160}, {106, 160}, {81, 173}, {106, 173}}) {
            stone_lamp(u, v, kThird);
        }
        plant(p_, 82, 168, Plant::spruce, rng_);
    }

    // ---- Finds off the main way ----

    // A bridge of ropes to the nearest needle, and a small shrine on it.
    void needle_shrine() {
        if (!shrine_) {
            return;
        }
        const Needle& n = needles_[*shrine_];
        const int cu = static_cast<int>(n.u), cv = std::clamp(static_cast<int>(n.v), 98, 126), h = n.top;
        const bool right = cu > kAxis;
        for (int v = cv - 5; v <= cv + 5; ++v) {
            for (int u = cu - 5; u <= cu + 5; ++u) {
                if (std::hypot(u - cu, v - cv) < 5.4) {
                    p_.set_top(u, v, h, look_.stone, natural_slopes(p_).rock);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        pavilion(cu, cv, 2, h, 5);
        p_.put(cu, h + 1, cv, "chiseled_stone_bricks");
        p_.put(cu, h + 2, cv, "amethyst_cluster[facing=up,waterlogged=false]");
        const int from = right ? 134 : 53, to = right ? cu - 4 : cu + 4, step = right ? 1 : -1, length = std::abs(to - from);
        for (int i = 0; i <= length; ++i) {
            const double t = static_cast<double>(i) / length;
            const double level = lerp(kSecond, h, t) - 2.2 * std::sin(t * 3.14159) * std::min(1.0, length / 14.0) + (i == 0 ? 0 : 0.5);
            const int y = static_cast<int>(std::floor(level));
            const bool high = level - y >= 0.5;
            for (int side = -2; side <= 2; ++side) {
                const int u = from + step * i, v = cv + side;
                for (int k = 1; k <= 3; ++k) {
                    p_.put(u, y + k, v, air);
                }
                if (std::abs(side) == 2) {
                    p_.put(u, y, v, look_.wood + "_slab[type=" + (high ? "top]" : "bottom]"));
                    p_.put(u, y + 1, v, look_.wood + "_fence");
                    if (i % 6 == 3) {
                        p_.put(u, y + 2, v, "lantern[hanging=false]");
                    }
                } else {
                    p_.put(u, y, v, look_.wood + "_slab[type=" + (high ? "top]" : "bottom]"));
                }
            }
        }
    }

    void waterfall() {
        const BlockId water = p_.id("water[level=0]");
        const Mix rock = natural_slopes(p_).rock;
        // From a basin on the second terrace along a channel to the edge, then straight down into the pond.
        for (int v = kBastion.v0; v <= 99; ++v) {
            for (int u = 73; u <= 78; ++u) {
                const bool bank = u == 73 || u == 78 || v == 99;
                const int top = kSecond - 1;
                for (int k = p_.top(u, v); k < top; ++k) {
                    p_.put(u, k, v, rock);
                }
                if (v >= kEnd2 && bank) {
                    p_.put(u, kSecond, v, look_.stone);
                    continue;
                }
                p_.put(u, top + (bank ? 1 : 0), v, bank ? rock.at(u, top, v) : water);
                p_.put(u, top + (bank ? 2 : 1), v, air);
                p_.put(u, top - 1, v, rock);
                p_.mark(u, v, bank ? Cover::built : Cover::water);
                if (!bank && v >= kEnd2) {
                    p_.put(u, kSecond, v, v == 94 || v == 95 ? BlockId(air) : BlockId(air));
                }
            }
        }
        for (int u = 72; u <= 79; ++u) {
            for (int h = kFirst + 1; h <= kSecond; ++h) {
                const bool wet = u >= 74 && u <= 77 && h < kSecond;
                if (wet) {
                    p_.put(u, h, 69, water);
                }
            }
        }
        // Two planks across the channel, where the railing walk passes.
        for (int u = 73; u <= 78; ++u) {
            for (const int v : {96, 97}) {
                p_.put(u, kSecond, v, look_.wood + "_slab[type=top]");
                p_.mark(u, v, Cover::path);
            }
        }
        cave(rock);
    }

    // Behind the falling water someone has made a home.
    void cave(const Mix& rock) {
        const int f = kFirst;
        for (int v = 69; v <= 84; ++v) {
            for (int u = 71; u <= 83; ++u) {
                for (int h = f; h <= f + 5; ++h) {
                    const bool passage = u >= 80 && u <= 81 && v <= 76 && h <= f + 3;
                    const double d = std::hypot((u - 77.5) / 4.6, (v - 79.0) / 4.4, (h - f - 1) / 4.3);
                    if (h == f) {
                        if ((passage || d < 1.1) && p_.cover(u, v) != Cover::water) {
                            p_.put(u, h, v, d < 1 ? Mix(p_.id("spruce_planks")) : rock);
                        }
                    } else if (passage || d < 1) {
                        p_.put(u, h, v, air);
                    } else if (v >= 70 && v <= 84 && p_.get(u, h, v) == air && u >= 72 && u <= 83) {
                        p_.put(u, h, v, rock);
                    }
                }
            }
        }
        const auto on_floor = [&](int u, int v, std::string_view what) {
            if (p_.get(u, f + 1, v) == air) {
                p_.put(u, f + 1, v, what);
            }
        };
        p_.bed(75, f + 1, 80, Side::back, "brown");
        on_floor(76, 81, "bookshelf");
        on_floor(77, 82, "chest[facing=north,type=single,waterlogged=false]");
        on_floor(74, 78, "crafting_table");
        on_floor(79, 81, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
        on_floor(78, 76, "brown_carpet");
        on_floor(77, 76, "potted_fern");
        p_.put(77, f + 4, 79, "lantern[hanging=true]");
    }

    World& w() { return p_.world(); }

    Plot p_;
    Rng rng_;
    TempleLook look_;
    std::uint64_t noise_;
    std::vector<Needle> needles_;
    std::optional<std::size_t> shrine_;
};

}  // namespace
}  // namespace special

void build_mountain_temple(World& world, const Atlas& atlas, const Site& site) { special::Temple(world, atlas, site).build(); }
