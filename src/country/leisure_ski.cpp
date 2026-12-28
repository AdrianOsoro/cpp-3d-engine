// A ski resort. The site is level, so the builder raises a mountain of its own along the back: a summit with a hut, runs
// of different steepness down its face, a chair lift, and a village with an ice rink at its foot.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

class SkiResort {
public:
    SkiResort(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "ski resort"), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), w_(world), rough_(rng_.bits()) {
        snow_ = w_.mix({{"snow_block", 1}});
        rock_ = w_.mix({{"stone", 4}, {"andesite", 3}, {"diorite", 1}, {"calcite", 1}});
        foot_ = D_ > W_ ? 52 : 40;
        summit_ = {W_ * (rng_.chance(0.5) ? 0.4 : 0.6), D_ - 15.0};
        high_ = std::min(36, D_ - foot_ - 11);
        way_ = {w_.mix({{"packed_mud", 1}, {"spruce_planks", 2}, {"stripped_spruce_wood[axis=y]", 1}}), w_.mix({{"cobblestone", 1}, {"andesite", 1}}), ""};
        square_ = {w_.mix({{"stone_bricks", 2}, {"andesite", 2}, {"polished_andesite", 2}}), w_.mix({{"cobblestone", 1}}), ""};
    }

    void build() {
        mountain();
        runs();
        summit();
        chair_lift();
        village();
        rink();
        trees();
        details();
        plant_rest(p_, 0.25, 0.05, 0);
        settle_snow();
        build_drive(p_, gate_u_, 2.6, gravel_path(w_));
    }

private:
    double shape(int u, int v) const {
        const double away = std::hypot((u - summit_.u) * 0.82, v - summit_.v);
        const double up = 1 - away / (summit_.v - foot_ + 3);
        const double edge = std::min({u, W_ - 1 - u, D_ - 1 - v});
        const double h = high_ * std::min(1.0, std::max(0.0, up) * 1.18) + 6 * (fbm2(rough_, u / 13.0, v / 13.0, 2) - 0.45) * smoothstep(0.02, 0.2, up);
        // Along the site's own borders it ends in cliffs.
        return std::max(0.0, h) * smoothstep(-1, 11, edge);
    }

    void mountain() {
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                const double h = shape(u, v);
                const double steep = std::max(std::abs(shape(u + 1, v) - shape(u - 1, v)), std::abs(shape(u, v + 1) - shape(u, v - 1))) / 2;
                if (h >= 0.5) {
                    p_.set_top(u, v, static_cast<int>(std::lround(h)), steep > 1.5 || (steep > 1.05 && noise2(rough_ ^ 4, u / 3.0, v / 3.0) > 0.6) ? rock_ : snow_, rock_);
                }
            }
        }
    }

    // Each run is cut into the slope at an even grade, level from side to side, with flags along both edges.
    void runs() {
        const double sv = summit_.v - 4, su = summit_.u;
        const double left = 14, right = W_ - 15.0;
        const auto run = [&](std::vector<P2> through, double half, std::string_view colour) {
            const std::vector<P2> line = curve(through, false, 0.4);
            const double n = static_cast<double>(line.size());
            std::vector<double> best(static_cast<std::size_t>(W_ * D_), 1e9);
            std::vector<int> level(best.size(), 0);
            for (std::size_t i = 0; i < line.size(); ++i) {
                const double t = static_cast<double>(i) / n, h = high_ * (1 - smoothstep(0, 1, t) * 0.35 - t * 0.65);
                for (int v = static_cast<int>(line[i].v) - 7; v <= line[i].v + 7; ++v) {
                    for (int u = static_cast<int>(line[i].u) - 7; u <= line[i].u + 7; ++u) {
                        const double d = std::hypot(u - line[i].u, v - line[i].v);
                        if (p_.inside(u, v) && u > 3 && v > 3 && u < W_ - 4 && v < D_ - 4 && d < best[static_cast<std::size_t>(v * W_ + u)]) {
                            best[static_cast<std::size_t>(v * W_ + u)] = d;
                            level[static_cast<std::size_t>(v * W_ + u)] = static_cast<int>(std::lround(h));
                        }
                    }
                }
            }
            for (int v = 4; v < D_ - 4; ++v) {
                for (int u = 4; u < W_ - 4; ++u) {
                    const double d = best[static_cast<std::size_t>(v * W_ + u)];
                    const int h = level[static_cast<std::size_t>(v * W_ + u)];
                    if (d <= half) {
                        p_.set_top(u, v, h, snow_, rock_);
                        p_.mark(u, v, Cover::path);
                    } else if (d < half + 4 && p_.cover(u, v) == Cover::free) {
                        const int bank = static_cast<int>((d - half) * 1.3), now = p_.top(u, v);
                        p_.set_top(u, v, std::clamp(now, h - bank, h + bank), std::abs(now - h) > 4 ? rock_ : snow_, rock_);
                    }
                }
            }
            for (std::size_t i = 12; i + 4 < line.size(); i += 15) {
                const double a = line[i + 3].u - line[i].u, b = line[i + 3].v - line[i].v, length = std::max(0.01, std::hypot(a, b));
                for (const int side : {-1, 1}) {
                    const int u = static_cast<int>(std::lround(line[i].u - b / length * side * (half + 0.6))), v = static_cast<int>(std::lround(line[i].v + a / length * side * (half + 0.6)));
                    if (p_.cover(u, v) == Cover::free) {
                        const int g = p_.top(u, v);
                        p_.put(u, g + 1, v, "spruce_fence");
                        p_.put(u, g + 2, v, "spruce_fence");
                        p_.put(u, g + 3, v, std::string(colour).append("_wool"));
                        p_.mark(u, v, Cover::planted);
                    }
                }
            }
        };
        const double f = foot_ + 1.0, m = (sv + f) / 2;
        const double far = su < W_ / 2.0 ? right : left, close = su < W_ / 2.0 ? left : right;
        // Gentle, in wide bows; medium; and one straight down.
        run({{su, sv}, {lerp(su, far, 0.55), sv - 3}, {far, m + 6}, {lerp(su, far, 0.7), m}, {lerp(su, far, 0.25), m - 3}, {lerp(su, far, 0.45), f + 6}, {lerp(su, far, 0.7), f - 3}}, 3.4, "blue");
        run({{su, sv}, {lerp(su, close, 0.6), sv - 6}, {lerp(su, close, 0.9), m}, {lerp(su, close, 0.55), f + 6}, {lerp(su, close, 0.5), f - 4}}, 3.0, "red");
        run({{su, sv}, {su - 2, m + 4}, {su + 2, f + 3}, {su, f - 5}}, 2.4, "black");
    }

    void summit() {
        const int su = static_cast<int>(summit_.u), sv = static_cast<int>(summit_.v);
        for (int v = sv - 6; v <= sv + 7; ++v) {
            for (int u = su - 13; u <= su + 13; ++u) {
                if (std::hypot((u - su) / 2.0, v - sv) < 6.6) {
                    p_.set_top(u, v, high_, snow_, rock_);
                    p_.mark(u, v, Cover::free);
                }
            }
        }
        // The hut, on the summit's level, with a terrace that looks down the runs.
        const int side = su < W_ / 2 ? 1 : -1, hu = su + side * 7;
        const Rect2 r{hu - 4, sv - 1, hu + 4, sv + 4};
        for (int v = r.v0 - 4; v <= r.v1 + 1; ++v) {
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                p_.set_top(u, v, high_, v < r.v0 - 1 ? Mix(p_.id("spruce_planks")) : snow_, rock_);
            }
        }
        cabin(r, high_, Side::front, "spruce");
        for (const int k : {-3, 3}) {
            parasol(p_, hu + k, r.v0 - 3, k < 0 ? "red" : "blue");
        }
        // A cross-shaped mark with arms that name the peaks around.
        const int cu = su - side * 4;
        for (int h = 1; h <= 5; ++h) {
            p_.put(cu, high_ + h, sv + 3, "stripped_spruce_log[axis=y]");
        }
        for (const int k : {-2, -1, 1, 2}) {
            p_.put(cu + k, high_ + (k < 0 ? 4 : 3), sv + 3, "spruce_slab[type=bottom]");
        }
        p_.mark(cu, sv + 3, Cover::built);
    }

    // A log cabin at any height, with a deep snow-covered roof.
    void cabin(const Rect2& r, int g, Side door, std::string_view wood) {
        const std::string log = std::string(wood).append("_log"), planks = std::string(wood).append("_planks");
        const int H = 4, span = r.depth() + 2;
        p_.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const bool side_u = u == r.u0 || u == r.u1, side_v = v == r.v0 || v == r.v1;
                p_.put(u, g, v, planks);
                for (int h = 1; h <= H; ++h) {
                    if (side_u && side_v) {
                        p_.put(u, g + h, v, log + "[axis=y]");
                    } else if (side_u || side_v) {
                        const int along = side_v ? u - r.u0 : v - r.v0;
                        p_.put(u, g + h, v, h >= 2 && h <= 3 && along % 3 != 0 ? std::string("glass_pane") : p_.axis(log, side_v));
                    } else {
                        p_.put(u, g + h, v, air);
                    }
                }
            }
        }
        for (int i = 0; i < span; ++i) {
            const int t = std::min(i, span - 1 - i), v = r.v0 - 1 + i, h = g + H + t;
            const bool ridge = i == span - 1 - i;
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                p_.put(u, h, v, ridge ? "dark_oak_slab[type=bottom]" : p_.stairs("dark_oak", i * 2 < span ? Side::back : Side::front));
                if (!ridge && t > 0) {
                    p_.put(u, h - 1, v, u == r.u0 || u == r.u1 ? planks : std::string("dark_oak_planks"));
                }
                if ((u == r.u0 || u == r.u1) && t > 0) {
                    for (int k = g + H + 1; k < h; ++k) {
                        p_.put(u, k, v, planks);
                    }
                }
                if (ridge) {
                    p_.put(u, h - 1, v, "dark_oak_planks");
                }
            }
        }
        const int du0 = door == Side::front || door == Side::back ? r.mid_u() : door == Side::left ? r.u0 : r.u1;
        const int dv0 = door == Side::front ? r.v0 : door == Side::back ? r.v1 : r.mid_v();
        p_.put(du0, g + 3, dv0, planks);
        p_.door(du0, g + 1, dv0, across(door), wood);
        p_.put(du0, g + 1, dv0 + dv(door), air);
        p_.put(r.mid_u(), g + H, r.mid_v(), "lantern[hanging=true]");
        p_.put(r.u0 + 1, g + 1, r.v1 - 1, p_.facing("barrel", Side::front, "open=false"));
        p_.put(r.u0 + 2, g + 1, r.v1 - 1, p_.facing("smoker", Side::front, "lit=false"));
        for (int u = r.u0 + 4; u < r.u1; u += 3) {
            p_.put(u, g + 1, r.v1 - 2, std::string(wood).append("_slab[type=top]"));
            p_.put(u, g + 1, r.v1 - 1, p_.stairs(wood, Side::back));
        }
    }

    // Cables from the village to the summit over three pairs of pylons, and chairs hanging from them.
    void chair_lift() {
        const int side = summit_.u < W_ / 2.0 ? -1 : 1, su = static_cast<int>(summit_.u) + side * 9;
        const int v0 = foot_ - 7, v1 = static_cast<int>(summit_.v) - 1;
        lift_u_ = su;
        const auto cable_at = [&](double v) {
            const double t = clamp01((v - v0) / (v1 - v0));
            return lerp(7, high_ + 6, t) + 3.0 * std::sin(t * 3.14159);  // high over the shoulder of the hill
        };
        for (int v = v0 + 1; v < v1; ++v) {
            for (const int k : {-3, 3}) {
                // The cable is one block per cell, joined by a vertical piece wherever it climbs.
                const int from = static_cast<int>(std::lround(cable_at(v))), to = static_cast<int>(std::lround(cable_at(v + 1)));
                for (int h = std::min(from, to); h <= std::max(from, to); ++h) {
                    p_.put_if_air(su + k, h, v, h == to ? p_.axis("iron_chain", false) : std::string("iron_chain[axis=y]"));
                }
                if ((v + (k > 0 ? 3 : 0)) % 6 == 0 && v > v0 + 2 && v < v1 - 3 && p_.top(su + k, v) < from - 4) {
                    p_.put(su + k, from - 1, v, "iron_bars");
                    p_.put(su + k, from - 2, v, "iron_bars");
                    for (int d = -1; d <= 1; ++d) {
                        p_.put_if_air(su + k + d, from - 3, v, p_.stairs("red_concrete", Side::front));
                    }
                }
            }
        }
        for (const double t : {0.22, 0.5, 0.78}) {
            const int v = static_cast<int>(lerp(v0, v1, t)), top = static_cast<int>(std::lround(cable_at(v)));
            for (int h = p_.top(su, v) + 1; h <= top + 1; ++h) {
                p_.put(su, h, v, "light_gray_concrete");
            }
            for (int k = -3; k <= 3; ++k) {
                p_.put(su + k, top + 1, v, "light_gray_concrete");
            }
            p_.mark(su, v, Cover::built);
        }
        station(su, v0 - 2, 0, Side::back);
        for (int v = v1 - 1; v <= v1 + 4; ++v) {
            for (int u = su - 5; u <= su + 5; ++u) {
                if (p_.inside(u, v)) {
                    p_.set_top(u, v, high_, snow_, rock_);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        station(su, v1 + 1, high_, Side::front);
        // From the top station people walk over to the runs.
        for (int u = std::min(su, static_cast<int>(summit_.u)); u <= std::max(su, static_cast<int>(summit_.u)); ++u) {
            for (int v = v1 - 3; v <= v1; ++v) {
                if (p_.cover(u, v) != Cover::built) {
                    p_.set_top(u, v, high_, snow_, rock_);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
    }

    // A wheel under an open roof.
    void station(int u, int v, int g, Side open) {
        for (int b = -2; b <= 2; ++b) {
            for (int a = -4; a <= 4; ++a) {
                p_.put(u + a, g, v + b, "smooth_stone");
                p_.mark(u + a, v + b, Cover::path);
                const bool post = std::abs(a) == 4 && std::abs(b) == 2;
                for (int h = 1; h <= 9; ++h) {
                    if (post && h < 9) {
                        p_.put(u + a, g + h, v + b, "spruce_log[axis=y]");
                    } else if (h == 6 && std::hypot(a, b) < 3.3 && std::hypot(a, b) > 1.8 && std::abs(b) < 3) {
                        p_.put(u + a, g + h, v + b, "yellow_concrete");
                    } else if (h == 6 && std::abs(a) + std::abs(b) < 2) {
                        p_.put(u + a, g + h, v + b, "gray_concrete");
                    }
                }
                p_.put(u + a, g + 9, v + b, "dark_oak_planks");
                p_.put(u + a, g + 10, v + b, std::abs(b) == 2 || std::abs(a) == 4 ? "air" : "dark_oak_slab[type=bottom]");
            }
        }
        p_.put(u, g + 7, v, "gray_concrete");
        p_.put(u, g + 8, v, "gray_concrete");
        for (const int a : {-2, 2}) {
            p_.put(u + a, g + 8, v, "lantern[hanging=true]");
        }
        p_.put(u + 3, g + 1, v - dv(open), "iron_bars");
        p_.put(u - 3, g + 1, v - dv(open), "iron_bars");
    }

    void village() {
        gate_u_ = W_ / 2;
        const double back = foot_ - 6.0;
        // The street from the road to the foot of the runs, and a square in its middle.
        pave_along(p_, curve(std::vector<P2>{{gate_u_ + 0.0, 0}, {gate_u_ + 0.0, 8}, {gate_u_ + 2.0, back / 2}, {gate_u_ + 0.0, back}}), 2.7, square_);
        pave_disc(p_, gate_u_, back / 2 + 1, 7, square_);
        car_park(p_, {gate_u_ + 8, 2, W_ - 5, 13}, 0.7, rng_);
        pave(p_, {gate_u_ + 1, 5, gate_u_ + 9, 8}, square_);
        // The hotel on one side of the square, chalets round about.
        Style grand = lodge_style(w_, "chalet", 4, 4);
        grand.roofs = {Roof::gable};
        grand.pitch = Pitch::steep;
        const Rect2 hotel{gate_u_ - 29, static_cast<int>(back / 2) - 6, gate_u_ - 9, static_cast<int>(back / 2) + 8};
        build_lodge(p_, hotel, Side::right, grand, rng_);
        doors_.push_back({hotel.u1 + 2.0, hotel.mid_v() + 0.0});
        for (int i = 0; i < 9; ++i) {
            static constexpr std::array<P2, 9> kPlaces{P2{0.1, 0.12}, {0.27, 0.1}, {0.72, 0.6}, {0.9, 0.5}, {0.08, 0.5}, {0.9, 0.85}, {0.1, 0.9}, {0.28, 0.95}, {0.7, 0.95}};
            const P2 wish{kPlaces[static_cast<std::size_t>(i)].u * W_, kPlaces[static_cast<std::size_t>(i)].v * back};
            const int across_u = rng_.pick(10, 12), across_v = rng_.pick(10, 12);
            const auto spot = free_spot(p_, across_u, across_v, wish, 2, 12);
            if (!spot || spot->v1 > foot_ - 1 || std::abs(spot->mid_u() - lift_u_) < 12) {
                continue;
            }
            Style chalet = lodge_style(w_, "chalet", 2, 2);
            chalet.materials.wall = i % 3 == 0 ? w_.mix({{"white_terracotta", 3}, {"calcite", 1}}) : i % 3 == 1 ? w_.mix({{"stripped_spruce_wood[axis=y]", 1}, {"spruce_planks", 2}}) : w_.mix({{"dark_oak_planks", 1}});
            const Side faces = std::abs(spot->mid_u() - gate_u_) > 12 ? (spot->mid_u() < gate_u_ ? Side::right : Side::left) : Side::front;
            build_lodge(p_, *spot, faces, chalet, rng_);
            doors_.push_back({spot->mid_u() + du(faces) * (spot->width() / 2 + 2.0), spot->mid_v() + dv(faces) * (spot->depth() / 2 + 2.0)});
            if (doors_.size() > 6) {
                break;
            }
        }
    }

    void rink() {
        for (const P2& wish : {P2{gate_u_ + 18.0, foot_ * 0.45}, P2{gate_u_ + 24.0, foot_ * 0.6}, P2{gate_u_ - 20.0, foot_ - 10.0}}) {
            const auto spot = free_spot(p_, 17, 11, wish, 1, 22);
            if (!spot || spot->v1 >= foot_) {
                continue;
            }
            const Rect2 r = *spot;
            p_.mark(r, Cover::built);
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    const int in = std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v});
                    p_.put(u, 0, v, in == 0 ? "smooth_stone" : (u == r.mid_u() || (std::abs(std::hypot(u - r.mid_u(), v - r.mid_v()) - 3) < 0.5)) ? "blue_ice" : "packed_ice");
                    if (in == 0) {
                        const bool gate = v == r.v0 && std::abs(u - r.mid_u()) < 2;
                        p_.put(u, 1, v, gate ? "air" : (u + v) % 4 == 0 ? "red_concrete" : "white_concrete");
                    }
                }
            }
            for (const int u : {r.u0, r.u1}) {
                for (const int v : {r.v0, r.v1}) {
                    for (int h = 1; h <= 6; ++h) {
                        p_.put(u, h, v, "spruce_fence");
                    }
                    p_.put(u, 7, v, "lantern[hanging=false]");
                }
            }
            // Strings of coloured lamps over the ice.
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                for (const int v : {r.v0, r.v1}) {
                    p_.put(u, 6, v, p_.axis("iron_chain", true));
                }
            }
            doors_.push_back({r.mid_u() + 0.0, r.v0 - 1.0});
            break;
        }
        for (const P2& door : doors_) {
            pave_way(p_, door, {gate_u_ + 0.0, foot_ / 2.0 - 2}, 1.6, way_);
        }
    }

    void trees() {
        for (int i = 0; i < 260; ++i) {
            const int u = rng_.pick(6, W_ - 7), v = rng_.pick(foot_ - 4, D_ - 7);
            const int g = p_.top(u, v);
            if (g > high_ - 5 || !p_.all_free({u - 1, v - 1, u + 1, v + 1}) || std::abs(u - lift_u_) < 7 || p_.get(u, g, v) != p_.id("snow_block")) {
                continue;
            }
            bool clear = true;
            for (int b = -3; b <= 3 && clear; b += 3) {
                for (int a = -3; a <= 3 && clear; a += 3) {
                    clear = p_.cover(u + a, v + b) != Cover::path && p_.get(u + a, g + 7, v + b) == air;
                }
            }
            if (clear) {
                plant(p_, u, v, rng_.chance(0.7) ? Plant::spruce : Plant::pine, rng_);
            }
        }
    }

    void details() {
        // Snow cannons beside the runs, racks with skis, a snowman, an igloo and a sledge or two.
        for (int i = 0; i < 40; ++i) {
            const int u = rng_.pick(8, W_ - 9), v = rng_.pick(foot_ + 2, D_ - 20);
            if (i % 8 == 0 && p_.cover(u, v) == Cover::free) {
                const int g = p_.top(u, v);
                p_.put(u, g + 1, v, "iron_bars");
                p_.put(u, g + 2, v, "yellow_concrete");
                p_.put(u, g + 2, v - 1, p_.stairs("light_gray_concrete", Side::back, true));
                p_.mark(u, v, Cover::built);
            }
        }
        if (const auto spot = free_spot(p_, 7, 7, {gate_u_ + 12.0, foot_ - 9.0}, 0, 30); spot && spot->v1 < foot_) {
            const int cu = spot->mid_u(), cv = spot->mid_v();
            for (int b = -3; b <= 3; ++b) {
                for (int a = -3; a <= 3; ++a) {
                    for (int h = 1; h <= 3; ++h) {
                        const double d = std::hypot(a, b, h - 0.5);
                        if (d < 3.4 && d > 2.3 && !(a == 0 && b < 0 && h < 3)) {
                            p_.put(cu + a, h, cv + b, (a + b + h) % 3 == 0 ? "packed_ice" : "snow_block");
                        }
                    }
                }
            }
            p_.mark(*spot, Cover::built);
            p_.put(cu + 1, 1, cv + 1, "lantern[hanging=false]");
        }
        for (int i = 0; i < 2; ++i) {
            if (const auto spot = free_spot(p_, 3, 1, {gate_u_ + (i == 0 ? 8.0 : -7.0), foot_ - 12.0}, 0, 20)) {
                const int u = spot->mid_u(), v = spot->v0;
                p_.put(u, 1, v, "snow_block");
                p_.put(u, 2, v, "snow_block");
                p_.put(u, 3, v, p_.facing("carved_pumpkin", Side::front));
                for (const int k : {-1, 1}) {
                    p_.put(u + k, 2, v, "spruce_fence");
                }
                p_.mark(*spot, Cover::built);
            }
        }
        static constexpr std::array kSkis{"red", "blue", "yellow", "lime"};
        for (int i = 0; i < 3; ++i) {
            if (const auto rack = free_spot(p_, 6, 1, {lift_u_ + (i - 1) * 9.0, foot_ - 12.0}, 0, 14)) {
                for (int u = rack->u0; u <= rack->u1; ++u) {
                    p_.put(u, 1, rack->v0, u == rack->u0 || u == rack->u1 ? "spruce_fence" : "end_rod[facing=up]");
                    p_.put(u, 2, rack->v0, u == rack->u0 || u == rack->u1 ? std::string("spruce_fence") : std::string(kSkis[static_cast<std::size_t>(u) % 4]).append("_wool_slab[type=bottom]"));
                }
                p_.mark(*rack, Cover::built);
            }
        }
        for (int v = 4; v < foot_ - 4; v += 7) {
            for (const int k : {-4, 4}) {
                if (p_.cover(gate_u_ + k, v) == Cover::free) {
                    lamp(p_, gate_u_ + k, v, "spruce_fence", 3);
                }
            }
        }
        pave_way(p_, {lift_u_ + 0.0, foot_ - 12.0}, {gate_u_ + 0.0, foot_ - 10.0}, 2, way_);
    }

    // Fresh snow on roofs, trees and rocks.
    void settle_snow() {
        const BlockId snow = p_.id("snow[layers=1]");
        for (int v = 0; v < D_; ++v) {
            for (int u = 0; u < W_; ++u) {
                int h = 80;
                while (h > 0 && p_.get(u, h, v) == air) {
                    --h;
                }
                const BlockId under = p_.get(u, h, v);
                const std::string what = p_.world().state(under);
                // Snow cannot lie on stairs and slabs, so where it covers a roof the roof itself is white.
                if (what.starts_with("minecraft:dark_oak_s") && noise2(rough_ ^ 8, (u + h) / 6.0, (v - h) / 6.0) > 0.3) {
                    p_.put(u, h, v, "smooth_quartz" + what.substr(what.find("dark_oak") + 8));
                    continue;
                }
                const bool full = what.contains("leaves") || (what.contains("dark_oak_planks") && h > 2) || what.ends_with("stone") || what.ends_with("andesite");
                if (full && h > 0 && unit_at(rough_, u, h, v) < 0.86) {
                    p_.put(u, h + 1, v, snow);
                }
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_;
    World& w_;
    std::uint64_t rough_;
    Mix snow_, rock_;
    Paving way_, square_;
    int foot_ = 0, high_ = 0, lift_u_ = 0, gate_u_ = 0;
    P2 summit_{};
    std::vector<P2> doors_;
};

}  // namespace

void build_ski_resort(World& world, const Atlas& atlas, const Site& site) { SkiResort(world, atlas, site).build(); }
