// Castle ruins. Walls are laid as if whole, but every column of masonry has its own height up to which it still stands;
// what fell lies beside it. Six layouts, five kinds of stone and nine small stories keep any two from looking alike.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

struct Stone {
    Mix wall, low, floor, rubble;
    std::string family, dressed;  // for "_stairs", "_slab", "_wall"; and a full block for arches and corners
};

Stone choose_stone(World& w, Climate climate, Rng& rng) {
    const int kind = climate == Climate::dry ? 1 : rng.pick(0, 4);
    switch (kind) {
        case 1:
            return {w.mix({{"sandstone", 4}, {"smooth_sandstone", 2}, {"cut_sandstone", 2}}), w.mix({{"sandstone", 3}, {"cut_sandstone", 1}, {"terracotta", 1}}),
                    w.mix({{"smooth_sandstone", 3}, {"sandstone", 1}, {"coarse_dirt", 1}}), w.mix({{"sandstone", 3}, {"cut_sandstone", 1}}), "sandstone", "chiseled_sandstone"};
        case 2:
            return {w.mix({{"deepslate_bricks", 5}, {"cracked_deepslate_bricks", 2}, {"cobbled_deepslate", 2}}), w.mix({{"cobbled_deepslate", 3}, {"deepslate_bricks", 2}, {"tuff", 1}}),
                    w.mix({{"deepslate_tiles", 3}, {"cobbled_deepslate", 2}, {"coarse_dirt", 1}}), w.mix({{"cobbled_deepslate", 3}, {"tuff", 1}}), "deepslate_brick", "polished_deepslate"};
        case 3:
            return {w.mix({{"bricks", 5}, {"granite", 2}, {"terracotta", 1}}), w.mix({{"cobblestone", 3}, {"granite", 2}, {"mossy_cobblestone", 1}}),
                    w.mix({{"polished_granite", 2}, {"bricks", 1}, {"coarse_dirt", 1}}), w.mix({{"bricks", 2}, {"granite", 2}}), "brick", "polished_granite"};
        case 4:
            return {w.mix({{"tuff_bricks", 5}, {"tuff", 3}, {"polished_tuff", 1}}), w.mix({{"tuff", 3}, {"mossy_cobblestone", 2}, {"tuff_bricks", 1}}),
                    w.mix({{"polished_tuff", 2}, {"tuff", 2}, {"coarse_dirt", 1}}), w.mix({{"tuff", 3}, {"cobblestone", 1}}), "tuff_brick", "chiseled_tuff_bricks"};
        default:
            return {w.mix({{"stone_bricks", 5}, {"cracked_stone_bricks", 2}, {"stone", 1}, {"andesite", 2}}), w.mix({{"mossy_stone_bricks", 3}, {"cobblestone", 2}, {"mossy_cobblestone", 2}, {"stone_bricks", 2}}),
                    w.mix({{"stone_bricks", 2}, {"cobblestone", 2}, {"coarse_dirt", 1}, {"moss_block", 1}}), w.mix({{"cobblestone", 3}, {"mossy_cobblestone", 2}, {"stone_bricks", 1}}), "stone_brick", "chiseled_stone_bricks"};
    }
}

enum class Layout { ring, motte, tower_house, round, great_hall, crag };
enum class Story { hermit, treasure_hunt, last_stand, feast, dragon, alchemist, tomb, dig, siege };

class Ruin {
public:
    Ruin(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "castle ruin"), rng_(p_.seed()), stone_(choose_stone(world, p_.climate(), rng_)), W_(p_.width()), D_(p_.depth()),
          decay_(rng_.range(0.0, 0.32)), age_(stream_seed(p_.seed(), "decay")) {
        // The site's own seed picks the layout and the story, so that all of them turn up.
        layout_ = static_cast<Layout>(rng_.pick(0, 5));
        story_ = static_cast<Story>(rng_.pick(0, 8));
        cu_ = W_ / 2.0 + rng_.range(-2, 2);
        cv_ = D_ / 2.0 + rng_.range(-1, 3);
    }

    void build() {
        for (int i = rng_.pick(1, 3); i > 0; --i) {
            const double angle = rng_.range(0, 6.28);
            breaches_.push_back({cu_ + std::cos(angle) * rng_.range(12, 22), cv_ + std::sin(angle) * rng_.range(12, 22)});
        }
        switch (layout_) {
            case Layout::ring: ring(); break;
            case Layout::motte: motte(); break;
            case Layout::tower_house: tower_house(); break;
            case Layout::round: round(); break;
            case Layout::great_hall: great_hall(); break;
            case Layout::crag: crag(); break;
        }
        weather();
        rubble();
        for (const auto& open : kept_open_) {
            open();
        }
        cellar();
        tell_story();
        drop_loose(p_, {0, 0, W_ - 1, D_ - 1}, -12, 60);
        overgrow();
        way_in();
        plant_rest(p_, p_.climate() == Climate::dry ? 0.1 : 0.3, 0.32, 0.07);
    }

private:
    // ---- Masonry ----

    double noise(double u, double v, double scale) const { return noise2(age_, u / scale + 50, v / scale + 50); }

    // How high the masonry of this column still stands, if it was `full` high.
    int standing(int u, int v, int full, double strength = 0) const {
        double share = 0.2 + 1.5 * noise(u, v, 7.5) - decay_ + strength;
        for (const P2& b : breaches_) {
            share -= 0.8 * (1 - smoothstep(3, 10, std::hypot(u - b.u, v - b.v)));
        }
        share += 0.16 * (unit_at(age_, u, 3, v) - 0.5);
        return share >= 1 ? full : std::max(1, static_cast<int>(full * share));
    }

    void lay(int u, int h, int v, int full, double strength = 0) {
        const int base = p_.top(u, v);
        if (h <= standing(u, v, full, strength)) {
            p_.put(u, base + h, v, h <= 2 + 2 * noise(v, u, 5) ? stone_.low : stone_.wall);
        }
        p_.mark(u, v, Cover::built);
    }

    // A straight wall of any direction. `outwards` is the sign of its outer side.
    void curtain(P2 a, P2 b, int full, double thick, int outwards, bool slits = true) {
        const double length = std::hypot(b.u - a.u, b.v - a.v), au = (b.u - a.u) / length, av = (b.v - a.v) / length;
        for (int v = static_cast<int>(std::min(a.v, b.v)) - 3; v <= std::max(a.v, b.v) + 3; ++v) {
            for (int u = static_cast<int>(std::min(a.u, b.u)) - 3; u <= std::max(a.u, b.u) + 3; ++u) {
                const double along = (u - a.u) * au + (v - a.v) * av, off = ((u - a.u) * -av + (v - a.v) * au) * outwards;
                if (along < -0.5 || along > length + 0.5 || off < -thick / 2 || off > thick / 2) {
                    continue;
                }
                const bool outer = off > thick / 2 - 1.05;
                const int step = static_cast<int>(along);
                const int top = outer ? full + (step % 4 < 2 ? 2 : 1) : full;
                const bool slit = slits && step % 7 == 3;
                for (int h = -1; h <= top; ++h) {
                    if (!(slit && (h == 4 || h == 5))) {
                        lay(u, h, v, full + 2);
                    }
                }
            }
        }
    }

    void curtain_ring(const std::vector<P2>& corners, int full, double thick) {
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const P2 a = corners[i], b = corners[(i + 1) % corners.size()];
            const double side = (cu_ - a.u) * -(b.v - a.v) + (cv_ - a.v) * (b.u - a.u);
            curtain(a, b, full, thick, side > 0 ? -1 : 1);
        }
    }

    // A round or square tower with floors, a stair and a door that faces `door`.
    void tower(double u0, double v0, double radius, bool square, int full, Side door, double strength = 0.1) {
        const int r = static_cast<int>(radius) + 1, cu = static_cast<int>(std::lround(u0)), cv = static_cast<int>(std::lround(v0));
        const int base = p_.top(cu, cv);
        const auto away = [&](int a, int b) { return square ? std::max(std::abs(a), std::abs(b)) * 1.0 : std::hypot(a, b); };
        for (int b = -r; b <= r; ++b) {
            for (int a = -r; a <= r; ++a) {
                const double d = away(a, b);
                const int u = cu + a, v = cv + b;
                if (d > radius + 0.3) {
                    continue;
                }
                p_.set_top(u, v, base, stone_.floor, subsoil(p_));
                p_.mark(u, v, Cover::built);
                const bool wall = d > radius - 1.2;
                if (wall) {
                    const bool slit = (a == 0 || b == 0) && !square ? true : square && (a == 0 || b == 0);
                    const bool merlon = square ? (std::abs(a) + std::abs(b)) % 2 == 0 : static_cast<int>((std::atan2(b, a) + 3.2) * radius / 1.6) % 2 == 0;
                    for (int h = -1; h <= full + (merlon ? 2 : 1); ++h) {
                        if (!(slit && h > 5 && h % 5 >= 2 && h % 5 <= 3)) {
                            lay(u, h, v, full + 2, strength);
                        }
                    }
                }
            }
        }
        // Floors sag and break where the wall beside them has gone.
        const BlockId boards = p_.id(p_.climate() == Climate::dry ? "acacia_planks" : "spruce_planks");
        for (int h = 5; h < full; h += 5) {
            for (int b = -r; b <= r; ++b) {
                for (int a = -r; a <= r; ++a) {
                    const int u = cu + a, v = cv + b;
                    if (away(a, b) <= radius - 1.2 && standing(u, v, full + 2, strength) >= h && noise(u + h * 7, v, 3.5) > 0.32) {
                        p_.put(u, base + h, v, boards);
                    }
                }
            }
        }
        // A stair of half steps up the inside.
        std::vector<std::pair<int, int>> way;
        const int turn_r = std::max(1, static_cast<int>(radius - 1.7));
        for (int i = 0; i < 64; ++i) {
            const double angle = i * 6.2832 / 64;
            const int a = square ? 0 : static_cast<int>(std::lround(std::cos(angle) * turn_r)), b = square ? 0 : static_cast<int>(std::lround(std::sin(angle) * turn_r));
            if (!square && (way.empty() || way.back() != std::pair{a, b})) {
                if (!way.empty() && way.back().first != a && way.back().second != b) {
                    way.emplace_back(way.back().first, b);
                }
                way.emplace_back(a, b);
            }
        }
        if (square) {
            for (int a = -turn_r; a < turn_r; ++a) { way.emplace_back(a, -turn_r); }
            for (int b = -turn_r; b < turn_r; ++b) { way.emplace_back(turn_r, b); }
            for (int a = turn_r; a > -turn_r; --a) { way.emplace_back(a, turn_r); }
            for (int b = turn_r; b > -turn_r; --b) { way.emplace_back(-turn_r, b); }
        } else if (way.size() > 1 && way.back() == way.front()) {
            way.pop_back();
        }
        const int steps = 2 * std::min(full - 1, standing(cu, cv, full, strength + 0.1));
        const int first = static_cast<int>(way.size()) * (static_cast<int>(door) + 1) / 4;
        for (int i = 0; i < steps; ++i) {
            const auto [a, b] = way[static_cast<std::size_t>(first + i) % way.size()];
            const int h = base + 1 + i / 2;
            p_.put(cu + a, h, cv + b, stone_.family + (i % 2 == 0 ? "_slab[type=bottom]" : "_slab[type=top]"));
            for (int k = 1; k <= 3; ++k) {
                p_.put(cu + a, h + k, cv + b, air);
            }
            if (i % 2 == 0 && i > 2) {
                p_.put(cu + a, h - 1, cv + b, stone_.family + "_slab[type=top]");
            }
        }
        kept_open_.push_back([this, cu, cv, r, radius, door, base] {
            for (int i = static_cast<int>(radius) - 2; i <= r + 1; ++i) {
                for (int h = 1; h <= 3; ++h) {
                    p_.put(cu + du(door) * i, base + h, cv + dv(door) * i, air);
                }
            }
            p_.put(cu + du(door) * r, p_.top(cu + du(door) * r, cv + dv(door) * r), cv + dv(door) * r, stone_.floor);
        });
    }

    // A rectangular building: thick walls, rows of windows, floors that have partly fallen in, a hearth.
    void keep(const Rect2& r, int full, int storey, Side door, double strength = 0.12, bool gothic = false) {
        const int base = p_.top(r.mid_u(), r.mid_v());
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                p_.set_top(u, v, base, stone_.floor, subsoil(p_));
                p_.mark(u, v, Cover::built);
                const int in = std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v});
                if (in > 1) {
                    if (storey < full && noise(u, v + 90, 4) > 0.36) {
                        for (int h = storey; h < full; h += storey) {
                            if (standing(u, v, full, strength) > h && noise(u + 5 * h, v, 4.5) > 0.38 && in <= 2 + 6 * noise(v, u + h, 6)) {
                                p_.put(u, base + h, v, p_.climate() == Climate::dry ? "acacia_planks" : "dark_oak_planks");
                            }
                        }
                    }
                    continue;
                }
                const bool side_u = u - r.u0 <= 1 || r.u1 - u <= 1;
                const int along = side_u ? v - r.v0 : u - r.u0, length = side_u ? r.depth() : r.width();
                const bool corner = (u - r.u0 <= 1 || r.u1 - u <= 1) && (v - r.v0 <= 1 || r.v1 - v <= 1);
                const int bay = gothic ? 5 : 6, spot = (along + (bay - length % bay) / 2) % bay;
                for (int h = -1; h <= full + (in == 0 && (u + v) % 4 < 2 ? 2 : 0); ++h) {
                    const int level = h % storey;
                    bool hole = false;
                    if (!corner && gothic) {
                        hole = spot >= 2 && spot <= 3 && h >= 3 && h <= full - 3;
                    } else if (!corner) {
                        hole = h > storey ? (spot >= 2 && spot <= 3 && level >= 2 && level <= 3) : (spot == 2 && level >= 3 && level <= 4 && h > 0);
                    }
                    if (!hole) {
                        lay(u, h, v, full + 2, strength + (corner ? 0.18 : 0));
                    }
                }
                if (corner && in == 0) {
                    for (int h = 1; h <= standing(u, v, full, strength + 0.18); h += 3) {
                        p_.put(u, base + h, v, stone_.dressed);
                    }
                }
            }
        }
        // Tracery left in the tall windows.
        if (gothic) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    if (std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v}) == 1 && noise(u, v, 2) > 0.45) {
                        for (int h = 3; h <= std::min(full - 3, standing(u, v, full, strength)); ++h) {
                            p_.put_if_air(u, base + h, v, "iron_bars");
                        }
                    }
                }
            }
        }
        // The hearth, in the wall across from the door.
        const int hu = r.mid_u() + (door == Side::left ? r.width() / 2 - 2 : door == Side::right ? -(r.width() / 2 - 2) : 0);
        const int hv = r.mid_v() + (door == Side::front ? r.depth() / 2 - 2 : door == Side::back ? -(r.depth() / 2 - 2) : 0);
        const bool along_u = dv(door) != 0;
        for (int k = -2; k <= 2; ++k) {
            const int u = hu + (along_u ? k : 0), v = hv + (along_u ? 0 : k);
            for (int h = 1; h <= 4; ++h) {
                p_.put(u, base + h, v, std::abs(k) == 2 || h > 3 ? Mix(p_.id(stone_.dressed)) : Mix(air));
            }
        }
        p_.put(hu, base, hv, "blackstone");
        p_.put(hu, base + 1, hv, p_.facing("campfire", Side::front, "lit=false,signal_fire=false,waterlogged=false"));
        kept_open_.push_back([this, r, door, base] {
            const int middle = dv(door) != 0 ? r.mid_u() : r.mid_v();
            for (int k = -1; k <= 1; ++k) {
                for (int in = -1; in <= 3; ++in) {
                    const int u = dv(door) != 0 ? middle + k : door == Side::left ? r.u0 + in : r.u1 - in;
                    const int v = dv(door) == 0 ? middle + k : door == Side::front ? r.v0 + in : r.v1 - in;
                    for (int h = 1; h <= (k == 0 ? 4 : 3); ++h) {
                        p_.put(u, base + h, v, air);
                    }
                    if (in >= 0) {
                        p_.put(u, base, v, stone_.floor);
                    }
                }
            }
        });
    }

    // Two towers with an arched passage and what is left of a portcullis. It faces the road.
    void gatehouse(int u, int v, int full, bool round_towers) {
        for (const int side : {-1, 1}) {
            tower(u + side * 6, v, 3.6, !round_towers, full + rng_.pick(0, 3), Side::back, 0.12);
        }
        for (int k = -3; k <= 3; ++k) {
            for (int b = -2; b <= 2; ++b) {
                const bool wall = std::abs(k) == 3;
                p_.set_top(u + k, v + b, 0, stone_.floor, subsoil(p_));
                for (int h = -1; h <= full; ++h) {
                    if (wall || h > (std::abs(k) == 2 ? 4 : 5)) {
                        lay(u + k, h, v + b, full + 1, 0.05);
                    }
                }
                if (!wall && b == 0) {
                    for (int h = 4 + static_cast<int>(3 * noise(u + k, v, 1.3)); h <= 5; ++h) {
                        p_.put_if_air(u + k, h, v + b, "iron_bars");
                    }
                }
            }
        }
        kept_open_.push_back([this, u, v] {
            for (int b = -6; b <= 6; ++b) {
                for (int k = -1; k <= 1; ++k) {
                    for (int h = 1; h <= 3; ++h) {
                        p_.put(u + k, h, v + b, air);
                    }
                    p_.mark(u + k, v + b, Cover::path);
                }
            }
        });
        gate_ = {static_cast<double>(u), v - 6.0};
    }

    // Uneven ground outside the walls, so the ruin does not stand on a table.
    void banks(const std::function<double(int, int)>& outside) {
        const Mix grass = soil(p_), dirt = subsoil(p_);
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                const double edge = smoothstep(0, 9, std::min({u, W_ - 1 - u, v, D_ - 1 - v}));
                const double road = smoothstep(2, 9, std::abs(u - gate_.u)) + (v > cv_ ? 1.0 : 0.0);
                const int h = static_cast<int>(std::lround(9.5 * std::max(0.0, noise(u + 200, v, 10) - 0.42) * edge * clamp01(outside(u, v) / 5) * std::min(1.0, road)));
                if (h > 0 && p_.cover(u, v) == Cover::free) {
                    p_.set_top(u, v, h, grass, dirt);
                }
            }
        }
    }

    // ---- Layouts ----

    void ring() {
        const int corners = rng_.pick(4, 6), full = rng_.pick(8, 11);
        const double reach = std::min(W_, D_) / 2.0 - 7;
        gate_ = {cu_, cv_ - reach};
        banks([&](int u, int v) { return std::hypot(u - cu_, v - cv_) - reach * 1.05; });
        std::vector<P2> at;
        // The front wall runs straight, so that the gatehouse sits squarely in it.
        const double half = 3.14159 / corners;
        for (int i = 0; i < corners; ++i) {
            const double angle = -1.5708 + half + i * 2 * half, r = reach * (i == 0 || i == corners - 1 ? 1.0 : rng_.range(0.86, 1.06));
            at.push_back({std::clamp(cu_ + std::cos(angle) * r * 1.12, 6.0, W_ - 7.0), std::clamp(cv_ + std::sin(angle) * r * 1.12, 6.0, D_ - 7.0)});
        }
        at.back().v = at.front().v;
        curtain_ring(at, full, 2.6);
        const bool round_towers = rng_.chance(0.7);
        for (std::size_t i = 0; i < at.size(); ++i) {
            if (rng_.chance(0.85)) {
                tower(at[i].u, at[i].v, rng_.range(3.6, 4.6), !round_towers, full + rng_.pick(3, 7), std::abs(at[i].u - cu_) > std::abs(at[i].v - cv_) ? (at[i].u < cu_ ? Side::right : Side::left) : (at[i].v < cv_ ? Side::back : Side::front));
            }
        }
        gatehouse(static_cast<int>(cu_), static_cast<int>(std::lround(at.front().v)), full + 1, round_towers);
        const int w = rng_.pick(12, 15), d = rng_.pick(11, 13), ku = static_cast<int>(cu_) + rng_.pick(-5, 1) - w / 2, kv = static_cast<int>(cv_) + 1;
        keep({ku, kv, ku + w, kv + d}, rng_.pick(15, 21), 5, Side::front);
        cellar_ = {ku + 3.0, kv + 3.0};
        court_ = {cu_ + 9, cv_ - 6};
        well(static_cast<int>(cu_) - 9, static_cast<int>(cv_) - 7);
    }

    void round() {
        const double reach = std::min(W_, D_) / 2.0 - 6;
        const int full = rng_.pick(7, 10);
        gate_ = {cu_, cv_ - reach};
        banks([&](int u, int v) { return std::hypot(u - cu_, v - cv_) - reach - 2; });
        for (int v = 0; v < D_; ++v) {
            for (int u = 0; u < W_; ++u) {
                const double d = std::hypot(u - cu_, v - cv_);
                if (d < reach && d > reach - 2.7) {
                    const int step = static_cast<int>((std::atan2(v - cv_, u - cu_) + 3.2) * reach);
                    const int top = d > reach - 1.1 ? full + (step % 4 < 2 ? 2 : 1) : full;
                    for (int h = -1; h <= top; ++h) {
                        if (!(step % 8 == 3 && (h == 4 || h == 5))) {
                            lay(u, h, v, full + 2);
                        }
                    }
                }
            }
        }
        const int towers = rng_.pick(2, 4);
        for (int i = 0; i < towers; ++i) {
            const double angle = 0.2 + i * 2.75 / std::max(1, towers - 1);
            const double u = cu_ + std::cos(angle) * (reach - 2), v = cv_ + std::sin(angle) * (reach - 2);
            tower(std::clamp(u, 6.0, W_ - 7.0), std::clamp(v, 6.0, D_ - 7.0), 4.2, false, full + rng_.pick(3, 6), std::abs(u - cu_) > std::abs(v - cv_) ? (u < cu_ ? Side::right : Side::left) : Side::front);
        }
        gatehouse(static_cast<int>(cu_), static_cast<int>(cv_ - reach + 2), full + 1, true);
        // A round keep with a wall of its own.
        tower(cu_, cv_ + 4, 8.2, false, rng_.pick(16, 23), Side::front, 0.16);
        cellar_ = {cu_ - 3, cv_ + 2};
        court_ = {cu_ + 13, cv_ - 4};
        well(static_cast<int>(cu_) - 13, static_cast<int>(cv_) - 5);
    }

    void motte() {
        const double mu = cu_ + rng_.range(-4, 4), mv = D_ - 23.0;
        const int high = rng_.pick(8, 11);
        gate_ = {cu_, 9};
        const Mix grass = soil(p_), dirt = subsoil(p_);
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                const double d = std::hypot(u - mu, v - mv) + 2 * (noise(u, v, 6) - 0.5);
                const int h = d < 9.6 ? high : static_cast<int>(std::lround(high * (1 - (d - 9.6) / 10.5)));
                if (h > 0) {
                    p_.set_top(u, v, h, grass, dirt);
                }
            }
        }
        // Steps straight up the front of the mound.
        const int su = static_cast<int>(std::lround(mu)), foot = static_cast<int>(mv - 20.5);
        for (int v = foot - 2; v <= static_cast<int>(mv) - 8; ++v) {
            const double share = clamp01((v - foot) / (mv - 9 - foot));
            const int h = std::min(high, static_cast<int>(std::lround(high * share)));
            for (int k = -2; k <= 2; ++k) {
                p_.set_top(su + k, v, h, std::abs(k) == 2 ? stone_.low : stone_.floor, dirt);
                p_.mark(su + k, v, Cover::path);
            }
        }
        // The shell keep on top.
        for (int b = -10; b <= 10; ++b) {
            for (int a = -10; a <= 10; ++a) {
                const double d = std::hypot(a, b);
                const int u = su + a, v = static_cast<int>(mv) + b;
                if (d > 9.3) {
                    continue;
                }
                p_.set_top(u, v, high, d > 6.8 ? stone_.floor : grass, dirt);
                if (d > 7) {
                    const int step = static_cast<int>((std::atan2(b, a) + 3.2) * 9);
                    for (int h = -1; h <= 9 + (d > 8.3 ? step % 4 < 2 ? 2 : 1 : 0); ++h) {
                        if (!(step % 7 == 3 && (h == 4 || h == 5))) {
                            lay(u, h, v, 11, 0.08);
                        }
                    }
                }
            }
        }
        kept_open_.push_back([this, su, mv, high] {
            for (int v = static_cast<int>(mv) - 11; v <= static_cast<int>(mv) - 5; ++v) {
                for (int k = -1; k <= 1; ++k) {
                    for (int h = 1; h <= 4; ++h) {
                        p_.put(su + k, high + h, v, air);
                    }
                }
            }
        });
        if (rng_.chance(0.6)) {
            tower(mu + 4, mv + 4, 3.5, rng_.chance(0.5), rng_.pick(14, 18), Side::front, 0.15);
        }
        // The bailey below, with a hall.
        const double left = 7, right = W_ - 8.0, front = 9, back = mv - 9;
        curtain({left, front}, {right, front}, 6, 2.2, -1);
        curtain({left, front}, {left, back}, 6, 2.2, 1);
        curtain({right, front}, {right, back}, 6, 2.2, -1);
        for (const double u : {left, right}) {
            tower(u, front, 3.6, true, rng_.pick(8, 11), u < cu_ ? Side::right : Side::left);
        }
        gatehouse(static_cast<int>(cu_), static_cast<int>(front), 7, false);
        const bool on_left = mu > cu_;
        const Rect2 hall = on_left ? Rect2{10, 15, 21, 27} : Rect2{W_ - 22, 15, W_ - 11, 27};
        for (int v = hall.v0 - 1; v <= hall.v1 + 1; ++v) {
            for (int u = hall.u0 - 1; u <= hall.u1 + 1; ++u) {
                p_.set_top(u, v, 0, grass, dirt);
            }
        }
        keep(hall, 9, 5, on_left ? Side::right : Side::left);
        cellar_ = {hall.u0 + 3.0, hall.v0 + 3.0};
        court_ = {on_left ? W_ - 15.0 : 15.0, 19};
        well(static_cast<int>(cu_) + (on_left ? 5 : -5), 20);
    }

    void tower_house() {
        const int half = rng_.pick(7, 8), ku = static_cast<int>(cu_), kv = static_cast<int>(cv_) + 2;
        const bool wet = p_.climate() == Climate::mild && rng_.chance(0.7);
        const double inner = half + 8, outer = inner + 5;
        gate_ = {cu_, cv_ - 20};
        banks([&](int u, int v) { return std::max(std::abs(u - cu_), std::abs(v - kv) * 1.0) - outer - 2; });
        const auto ring_at = [&](int u, int v) {  // a rounded square
            return std::pow(std::pow(std::abs(u - cu_), 4) + std::pow(std::abs(v - kv), 4), 0.25) + 1.5 * (noise(u, v, 7) - 0.5);
        };
        const Mix mud = p_.world().mix({{"mud", 2}, {"coarse_dirt", 1}, {"clay", 1}}), grass = soil(p_), dirt = subsoil(p_);
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                const double d = ring_at(u, v);
                if (d > inner && d < outer) {
                    const double deep = 1 - std::abs(d - (inner + outer) / 2) / 2.5;
                    const int depth = 1 + static_cast<int>(2.4 * deep);
                    if (wet) {
                        p_.set_top(u, v, 0, grass, dirt);
                        for (int h = -depth; h <= 0; ++h) {
                            p_.put(u, h, v, h == -depth ? mud : Mix(p_.id("water[level=0]")));
                        }
                        p_.mark(u, v, Cover::water);
                        if (depth > 1 && noise(u, v, 4) > 0.62 && unit_at(age_, u, 9, v) < 0.4) {
                            p_.put(u, 1, v, "lily_pad");
                        }
                    } else {
                        p_.set_top(u, v, -depth, grass, dirt);
                    }
                } else if (d <= inner && d > inner - 2.2) {
                    p_.set_top(u, v, 0, grass, dirt);
                    for (int h = 0; h <= 4; ++h) {
                        lay(u, h, v, 5, -0.05);
                    }
                }
            }
        }
        const int full = rng_.pick(20, 27);
        keep({ku - half, kv - half, ku + half, kv + half}, full, 5, Side::front, 0.2);
        for (const int side : {-1, 1}) {
            if (rng_.chance(0.75)) {  // corner turrets
                tower(ku + side * half, kv + half * (rng_.chance(0.5) ? 1 : -1), 2.8, false, full + 3, side < 0 ? Side::right : Side::left, 0.2);
            }
        }
        // A bridge over the moat.
        const int from = static_cast<int>(kv - outer) - 2, to = static_cast<int>(kv - inner) + 3;
        kept_open_.push_back([this, ku, from, to, kv, half] {
            const Mix deck = p_.world().mix({{"spruce_planks", 3}, {"oak_planks", 1}});
            for (int v = from; v <= to; ++v) {
                for (int k = -2; k <= 2; ++k) {
                    p_.set_top(ku + k, v, p_.cover(ku + k, v) == Cover::water ? 0 : 0, stone_.floor, stone_.low);
                    p_.put(ku + k, 0, v, std::abs(k) == 2 ? stone_.low : deck);
                    for (int h = 1; h <= 4; ++h) {
                        p_.put(ku + k, h, v, air);
                    }
                    if (std::abs(k) == 2 && noise(ku + k, v, 2) > 0.42) {
                        p_.put(ku + k, 1, v, stone_.family + "_wall");
                    }
                    p_.mark(ku + k, v, Cover::path);
                }
            }
            for (int v = to; v < kv - half; ++v) {
                for (int k = -1; k <= 1; ++k) {
                    p_.put(ku + k, 0, v, stone_.floor);
                    p_.mark(ku + k, v, Cover::path);
                    for (int h = 1; h <= 3; ++h) {
                        p_.put(ku + k, h, v, air);
                    }
                }
            }
        });
        gate_ = {static_cast<double>(ku), static_cast<double>(from)};
        cellar_ = {ku - half + 3.0, kv - half + 3.0};
        court_ = {cu_ - inner + 5.5, kv - half + 0.0};
        court_small_ = true;
    }

    void great_hall() {
        gate_ = {cu_, 10};
        banks([&](int u, int v) { return std::max(std::abs(u - cu_) - W_ / 2.0 + 12, std::abs(v - cv_) - D_ / 2.0 + 12) + 3; });
        const int back = D_ - 11;
        const Rect2 hall{8, back - 13, W_ - 25, back};
        const Mix grass = soil(p_), dirt = subsoil(p_);
        for (int v = 8; v <= D_ - 7; ++v) {
            for (int u = 6; u <= W_ - 7; ++u) {
                p_.set_top(u, v, 0, grass, dirt);
            }
        }
        keep(hall, rng_.pick(11, 14), 20, Side::front, 0.1, true);
        // Buttresses, and pillars that once held the roof.
        for (int u = hall.u0 + 5; u < hall.u1 - 3; u += 5) {
            for (int b = 1; b <= 2; ++b) {
                for (int h = 1; h <= 9 - 3 * b; ++h) {
                    lay(u, h, hall.v1 + b, 9);
                }
            }
            for (const int v : {hall.v0 + 4, hall.v1 - 4}) {
                const int left = rng_.pick(1, 9);
                for (int h = 1; h <= left; ++h) {
                    p_.put(u, h, v, h == 1 || h == 9 ? stone_.wall : Mix(p_.id(stone_.dressed)));
                }
            }
        }
        const int cu0 = W_ - 21, cv0 = back - 24;
        keep({cu0, cv0, cu0 + 12, back - 4}, rng_.pick(9, 12), 20, Side::left, 0.05, true);  // the chapel
        for (int k = -1; k <= 1; ++k) {
            p_.put(cu0 + 6 + k, 1, back - 7, stone_.family + "_slab[type=double]");
        }
        tower(hall.u0 + 1, hall.v0 - 1, 4.4, rng_.chance(0.5), rng_.pick(17, 22), Side::front, 0.15);
        curtain({8, 10}, {W_ - 9.0, 10}, 6, 2.2, -1);
        curtain({8, 10}, {8, hall.v0 - 4.0}, 6, 2.2, 1);
        curtain({W_ - 9.0, 10}, {W_ - 9.0, cv0 + 1.0}, 6, 2.2, -1);
        gatehouse(static_cast<int>(cu_), 10, 8, rng_.chance(0.5));
        cellar_ = {hall.mid_u() + 5.0, hall.v0 + 3.0};
        court_ = {20, hall.v0 - 9.0};
        well(static_cast<int>(cu_) + 8, static_cast<int>(cv_) - 8);
    }

    void crag() {
        const int high = rng_.pick(9, 13);
        const double ru = cu_, rv = cv_ + 4;
        gate_ = {cu_, 4};
        const Mix rock = p_.climate() == Climate::dry ? p_.world().mix({{"terracotta", 2}, {"red_sandstone", 2}, {"orange_terracotta", 1}})
                                                      : p_.world().mix({{"stone", 4}, {"andesite", 3}, {"cobblestone", 1}, {"mossy_cobblestone", 1}});
        const Mix grass = soil(p_), dirt = subsoil(p_);
        const auto rise = [&](int u, int v) {
            const double d = std::hypot((u - ru) * 0.92, v - rv) + 5 * (noise(u, v, 7) - 0.5);
            const double edge = std::min({u, W_ - 1 - u, v, D_ - 1 - v}) / 3.0;
            // A flat top, a cliff, and a skirt of fallen rock.
            const double h = d < 17 ? high : d < 19.5 ? lerp(high, 4, (d - 17) / 2.5) : lerp(4, 0, clamp01((d - 19.5) / 6));
            return static_cast<int>(std::lround(h * clamp01(edge)));
        };
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                const int h = rise(u, v);
                if (h > 0) {
                    const bool cliff = h > 3 && h < high;
                    p_.set_top(u, v, h, cliff || noise(u, v, 3) > 0.66 ? rock : grass, h > 2 ? rock : dirt);
                }
            }
        }
        // A causeway climbs along the front and turns up to the gate.
        const int gu = static_cast<int>(cu_), side = rng_.chance(0.5) ? 1 : -1;
        const std::vector<P2> way = curve(std::vector<P2>{{gu + 0.0, 2}, {gu + side * 10.0, 5}, {gu + side * 17.0, 13}, {gu + side * 13.0, 21}, {gu + side * 4.0, 23}, {gu + 0.0, 28}}, false, 0.4);
        for (std::size_t i = 0; i < way.size(); ++i) {
            const double share = clamp01((static_cast<double>(i) / static_cast<double>(way.size()) - 0.06) / 0.78);
            const int h = static_cast<int>(std::lround(high * share));
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    const int u = static_cast<int>(std::lround(way[i].u)) + a, v = static_cast<int>(std::lround(way[i].v)) + b;
                    if (std::hypot(a, b) < 2.3) {
                        p_.set_top(u, v, h, stone_.floor, stone_.low);
                        p_.mark(u, v, Cover::path);
                    }
                }
            }
        }
        // Walls follow the edge of the rock.
        for (int v = 4; v < D_ - 4; ++v) {
            for (int u = 4; u < W_ - 4; ++u) {
                if (p_.cover(u, v) != Cover::free || p_.top(u, v) != high) {
                    continue;
                }
                int lowest = high;
                for (const auto& [a, b] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}) {
                    lowest = std::min(lowest, p_.top(u + a, v + b));
                }
                if (lowest < high - 2) {
                    const int step = (u + v) % 4;
                    for (int h = 0; h <= 6 + (step < 2 ? 1 : 0); ++h) {
                        lay(u, h, v, 7, 0.02);
                    }
                }
            }
        }
        const int ku = static_cast<int>(ru) - 5, kv = static_cast<int>(rv);
        keep({ku, kv, ku + 11, kv + 10}, rng_.pick(15, 20), 5, Side::front, 0.15);
        tower(ru + (side > 0 ? -10 : 10), rv - 1, 3.7, false, rng_.pick(11, 16), side > 0 ? Side::right : Side::left, 0.15);
        kept_open_.push_back([this, way, high] {
            for (std::size_t i = 0; i < way.size(); ++i) {
                const int u = static_cast<int>(std::lround(way[i].u)), v = static_cast<int>(std::lround(way[i].v));
                for (int b = -1; b <= 1; ++b) {
                    for (int a = -1; a <= 1; ++a) {
                        for (int h = 1; h <= 4; ++h) {
                            p_.put(u + a, p_.top(u + a, v + b) + h, v + b, air);
                        }
                    }
                }
            }
            (void)high;
        });
        cellar_ = {ku + 3.0, kv + 3.0};
        cellar_top_ = high;
        court_ = {ru + (side > 0 ? 8 : -8), rv - 5};
        court_small_ = true;
        gate_ = {static_cast<double>(gu), 2};
    }

    void well(int u, int v) {
        const int g = p_.top(u, v);
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                if (p_.cover(u + a, v + b) != Cover::free) {
                    return;
                }
            }
        }
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                p_.put(u + a, g + 1, v + b, stone_.family + "_wall");
                p_.put(u + a, g, v + b, stone_.low);
                p_.put(u + a, g - 1, v + b, stone_.low);
                p_.put(u + a, g - 2, v + b, stone_.low);
                p_.mark(u + a, v + b, Cover::built);
            }
        }
        p_.put(u, g + 1, v, air);
        p_.put(u, g, v, "water[level=0]");
        p_.put(u, g - 1, v, "water[level=0]");
        for (const int a : {-1, 1}) {
            for (int h = 2; h <= 3; ++h) {
                p_.put(u + a, g + h, v, "spruce_fence");
            }
        }
        p_.put(u - 1, g + 4, v, "spruce_slab[type=bottom]");
        p_.put(u, g + 4, v, "spruce_slab[type=bottom]");
        p_.put(u + 1, g + 4, v, "spruce_slab[type=bottom]");
    }

    // ---- Age ----

    // Broken masonry ends in slabs and loose steps rather than in clean blocks.
    void weather() {
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                if (p_.cover(u, v) != Cover::built) {
                    continue;
                }
                for (int h = 46; h > p_.top(u, v) + 1; --h) {
                    const BlockId here = p_.get(u, h, v);
                    if (here == air) {
                        continue;
                    }
                    const double roll = unit_at(age_, u, h, v);
                    if (p_.world().state(here).contains('[') || p_.world().state(here).ends_with("planks") || p_.world().state(here).ends_with("iron_bars")) {
                        break;
                    }
                    if (roll < 0.22) {
                        p_.put(u, h, v, stone_.family + "_slab[type=bottom]");
                    } else if (roll < 0.45) {
                        p_.put(u, h, v, p_.stairs(stone_.family, all_sides[static_cast<int>(roll * 1000) % 4]));
                    }
                    break;
                }
            }
        }
    }

    // Heaps at the foot of walls that have lost much.
    void rubble() {
        for (int v = 2; v < D_ - 2; ++v) {
            for (int u = 2; u < W_ - 2; ++u) {
                const Cover here = p_.cover(u, v);
                const int g = p_.top(u, v);
                if (here == Cover::water || here == Cover::path || p_.get(u, g + 1, v) != air || p_.get(u, g + 2, v) != air) {
                    continue;
                }
                double heap = -0.55;
                for (const P2& b : breaches_) {
                    heap += 1.3 * (1 - smoothstep(1, 9, std::hypot(u - b.u, v - b.v)));
                }
                bool beside = false;
                for (const Side side : all_sides) {
                    const int bu = u + 2 * du(side), bv = v + 2 * dv(side);
                    beside |= p_.cover(bu, bv) == Cover::built && p_.get(bu, p_.top(bu, bv) + 1, bv) != air;
                }
                heap += (beside ? 0.35 : 0) + 1.1 * (noise(u, v, 4) - 0.5);
                if (heap <= 0 || (here == Cover::built && heap < 0.35)) {
                    continue;
                }
                const double roll = unit_at(age_, u, 77, v);
                const int high = heap > 0.75 ? 2 : 1;
                for (int h = 1; h < high; ++h) {
                    p_.put(u, g + h, v, stone_.rubble);
                }
                if (roll < 0.3) {
                    p_.put(u, g + high, v, stone_.family + "_slab[type=bottom]");
                } else if (roll < 0.5) {
                    p_.put(u, g + high, v, p_.stairs(stone_.family, all_sides[static_cast<int>(roll * 1000) % 4]));
                } else if (roll < 0.85) {
                    p_.put(u, g + high, v, stone_.rubble);
                }
                if (here == Cover::free) {
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
    }

    // A whole block of building stone, on or against which things can grow.
    bool masonry(BlockId block) const {
        if (block == air) {
            return false;
        }
        const std::string& what = p_.world().state(block);
        return !what.contains('[') && (what.ends_with("bricks") || what.ends_with("stone") || what.ends_with("deepslate") || what.contains("tuff") ||
                                       what.ends_with("granite") || what.ends_with("andesite") || what.ends_with("terracotta") || what.ends_with("deepslate_tiles") || what.ends_with("planks"));
    }

    // Ivy, moss and leaves, and trees that have grown up inside.
    void overgrow() {
        const bool green = p_.climate() == Climate::mild;
        const double much = green ? rng_.range(0.35, 0.62) : 0.12;
        const std::string leaf = p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : p_.climate() == Climate::dry ? "acacia_leaves[persistent=true]" : "oak_leaves[persistent=true]";
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                if (p_.cover(u, v) == Cover::water) {
                    continue;
                }
                const int g = p_.top(u, v);
                // Ivy climbs from the ground or hangs from a broken top, each strand to its own length.
                const double patch = noise(u, v, 4.5), strand = unit_at(age_ ^ 7, u, 1, v);
                const int climbs = patch < much ? static_cast<int>((much - patch) * 30 * strand + 1) : 0;
                int crest = g;
                for (const Side side : all_sides) {
                    for (int h = g + 28; h > crest; --h) {
                        if (masonry(p_.get(u + du(side), h, v + dv(side)))) {
                            crest = h;
                        }
                    }
                }
                const int hangs = noise(u + 70, v, 3.5) < much ? static_cast<int>(7 * strand * strand * 1.6) : 0;
                for (int h = g + 1; h < g + 30; ++h) {
                    if (p_.get(u, h, v) != air) {
                        continue;
                    }
                    if (green && (h - g <= climbs || (h <= crest && h > crest - hangs))) {
                        p_.ivy(u, h, v);
                    }
                    if (p_.get(u, h, v) != air || !masonry(p_.get(u, h - 1, v))) {
                        continue;
                    }
                    const double roll = unit_at(age_ ^ 8, u, h, v);
                    if (h == g + 1 ? roll < much * 0.3 : roll < much * 0.55) {
                        if (green || p_.climate() == Climate::cold) {
                            p_.put(u, h, v, green ? "moss_carpet" : "snow[layers=1]");
                        }
                    } else if (h > g + 2 && roll < much * 0.55 + 0.03) {
                        p_.put(u, h, v, leaf);
                    }
                }
            }
        }
        // One or two trees in the court or against a wall.
        for (int i = 0, tries = 0; i < (green ? rng_.pick(2, 4) : 1) && tries < 60; ++tries) {
            const int u = static_cast<int>(cu_) + rng_.pick(-17, 17), v = static_cast<int>(cv_) + rng_.pick(-14, 17);
            if (p_.all_free({u - 1, v - 1, u + 1, v + 1}) && std::hypot(u - court_.u, v - court_.v) > 7) {
                plant(p_, u, v, common_tree(p_.climate(), rng_), rng_);
                ++i;
            }
        }
    }

    void way_in() {
        const Paving track{p_.world().mix({{"packed_mud", 4}, {"rooted_dirt", 3}, {"coarse_dirt", 1}}), p_.world().mix({{"rooted_dirt", 2}, {"coarse_dirt", 1}}), ""};
        const int from = std::clamp(static_cast<int>(gate_.u) + rng_.pick(-9, 9), 6, W_ - 7);
        const std::vector<P2> line = curve(std::vector<P2>{{from + 0.0, 0}, {from + 0.0, 2}, {gate_.u, std::max(2.5, gate_.v - 1)}, {gate_.u, gate_.v + 4}});
        for (const P2& at : line) {  // no bank stands in the way
            for (int k = -3; k <= 3; ++k) {
                const int u = static_cast<int>(std::lround(at.u)) + k, v = static_cast<int>(std::lround(at.v));
                if (v < gate_.v - 0.5 && p_.top(u, v) > 0 && layout_ != Layout::crag) {
                    p_.set_top(u, v, std::max(0, std::abs(k) - 2), soil(p_), subsoil(p_));
                }
                for (int h = 1; h <= 3 && std::abs(k) < 2; ++h) {
                    if (v < gate_.v) {
                        p_.put(u, p_.top(u, v) + h, v, air);
                    }
                }
            }
        }
        pave_along(p_, line, 1.9, track);
        build_drive(p_, from, 1.9, track);
        // A board for visitors.
        const int su = from + 4;
        if (p_.cover(su, 3) == Cover::free) {
            p_.put(su, p_.top(su, 3) + 1, 3, "spruce_fence");
            p_.put(su, p_.top(su, 3) + 2, 3, "spruce_planks");
            p_.put(su, p_.top(su, 3) + 3, 3, "spruce_slab[type=bottom]");
            p_.mark(su, 3, Cover::built);
        }
    }

    // ---- Below ----

    static constexpr int kDown = 6;  // from the floor above to the floor below

    // Steps down from inside the keep to a vaulted room.
    void cellar() {
        const int u0 = static_cast<int>(cellar_.u), v0 = static_cast<int>(cellar_.v), g = cellar_top_;
        const Side ahead = v0 + 20 < D_ - 2 ? Side::back : Side::front;
        const int turn_u = u0 > W_ / 2 ? -1 : 1;
        // The steps run sideways, then the room lies beyond them.
        const Side down = turn_u > 0 ? Side::right : Side::left;
        for (int i = 0; i < kDown; ++i) {
            for (int k = 0; k < 2; ++k) {
                const int u = u0 + turn_u * i, v = v0 + k;
                p_.put(u, g - i, v, p_.stairs(stone_.family, across(down)));
                p_.put(u, g - i - 1, v, stone_.low);
                for (int h = g - i + 1; h <= g + 3; ++h) {
                    if (h <= g || p_.get(u, h, v) != air) {
                        p_.put(u, h, v, air);
                    }
                }
            }
            for (const int k : {-1, 2}) {
                for (int h = g - i - 1; h < g; ++h) {
                    p_.put(u0 + turn_u * i, h, v0 + k, stone_.low);
                }
            }
        }
        for (int k = 0; k < 2; ++k) {  // free floor in front of the first step
            for (int h = 1; h <= 3; ++h) {
                p_.put(u0 - turn_u, g + h, v0 + k, air);
            }
            p_.put(u0 - turn_u, g, v0 + k, stone_.floor);
        }
        const int floor = g - kDown, long_side = rng_.pick(13, 17), across_room = rng_.pick(8, 10);
        const int near_u = u0 + turn_u * kDown, far_u = std::clamp(near_u + turn_u * long_side, 2, W_ - 3);
        const int near_v = ahead == Side::back ? v0 - 2 : v0 + 3 - across_room, far_v = near_v + across_room;
        room_ = {std::min(near_u, far_u), std::clamp(near_v, 2, D_ - 3), std::max(near_u, far_u), std::clamp(far_v, 2, D_ - 3)};
        for (int v = room_.v0 - 1; v <= room_.v1 + 1; ++v) {
            for (int u = room_.u0 - 1; u <= room_.u1 + 1; ++u) {
                const bool wall = !room_.contains(u, v);
                const bool stairway = (v == v0 || v == v0 + 1) && u == near_u - turn_u;
                p_.put(u, floor, v, stone_.floor);
                p_.put(u, floor + kDown - 1, v, stone_.low);
                for (int h = floor + 1; h <= floor + kDown - 2; ++h) {
                    if (wall && !stairway) {
                        p_.put(u, h, v, stone_.low);
                    } else if (!wall) {
                        p_.put(u, h, v, air);
                    }
                }
            }
        }
        // Vault ribs on short pillars.
        for (int u = room_.u0 + 2; u <= room_.u1 - 1; u += 4) {
            for (const auto& [v, side] : {std::pair{room_.v0, Side::front}, {room_.v1, Side::back}}) {
                for (int h = 1; h <= 3; ++h) {
                    if (v != v0 && v != v0 + 1) {
                        p_.put(u, floor + h, v, h == 3 ? p_.stairs(stone_.family, side, true) : stone_.family + "_wall");
                    }
                }
                p_.put(u, floor + 4, v, stone_.dressed);
                p_.put(u, floor + 4, v - dv(side), p_.stairs(stone_.family, side, true));
            }
            p_.put(u, floor + 4, room_.mid_v(), stone_.family + "_slab[type=top]");
            if ((u - room_.u0) % 8 == 2) {
                p_.put(u, floor + 3, room_.mid_v(), "lantern[hanging=true]");
            }
        }
        floor_ = floor;
        far_ = turn_u > 0 ? room_.u1 : room_.u0;
        // Forgotten stores near the steps, webs in the corners.
        for (int i = 0; i < 5; ++i) {
            const int u = near_u + turn_u * (2 + i), v = v0 > room_.mid_v() ? room_.v0 : room_.v1;
            if (rng_.chance(0.7) && p_.get(u, floor + 1, v) == air) {
                p_.put(u, floor + 1, v, p_.facing("barrel", rng_.chance(0.5) ? Side::front : Side::left, "open=false"));
                if (rng_.chance(0.35)) {
                    p_.put(u, floor + 2, v, "barrel[facing=up,open=false]");
                }
            }
        }
        for (const int u : {room_.u0, room_.u1}) {
            for (const int v : {room_.v0, room_.v1}) {
                p_.put_if_air(u, floor + 4, v, "cobweb");
            }
        }
    }

    // ---- Stories ----

    // Something on the floor of the cellar's far half; a counts from the far wall towards the steps.
    void below(int a, int h, int v, std::string_view what) {
        const int u = far_ + (far_ == room_.u1 ? -a : a);
        if (room_.contains(u, v)) {
            p_.put(u, floor_ + h, v, what);
        }
    }
    Side towards_steps() const { return far_ == room_.u1 ? Side::left : Side::right; }

    // Something on a free place in the court.
    bool above(int a, int h, int b, std::string_view what) {
        const int u = static_cast<int>(court_.u) + a, v = static_cast<int>(court_.v) + b;
        if (h == 1 && (p_.cover(u, v) == Cover::built || p_.cover(u, v) == Cover::water || p_.cover(u, v) == Cover::path)) {
            return false;
        }
        if (h > 1 && p_.get(u, p_.top(u, v) + h - 1, v) == air) {
            return false;
        }
        p_.put(u, p_.top(u, v) + h, v, what);
        p_.mark(u, v, Cover::planted);
        return true;
    }

    void tent(int a, int b, std::string_view colour) {
        const std::string wool(colour);
        for (int i = 0; i < 4; ++i) {
            above(a - 1, 1, b + i, p_.stairs(wool + "_wool", Side::right));
            above(a + 1, 1, b + i, p_.stairs(wool + "_wool", Side::left));
            const int u = static_cast<int>(court_.u) + a, v = static_cast<int>(court_.v) + b + i;
            if (p_.cover(u, v) == Cover::free || p_.cover(u, v) == Cover::planted) {
                p_.put(u, p_.top(u, v) + 2, v, wool + "_wool");
                p_.put(u, p_.top(u, v) + 1, v, i == 3 ? "white_wool" : "brown_carpet");
                p_.mark(u, v, Cover::planted);
            }
        }
    }

    void tell_story() {
        const int mid = room_.mid_v();
        const Side out = towards_steps();
        switch (story_) {
            case Story::hermit:  // someone still lives down here
                below(0, 1, room_.v0, p_.facing("chest", out, "type=single,waterlogged=false"));
                p_.bed(far_ + 2 * du(out), floor_ + 1, room_.v1, across(out), "brown");
                below(3, 1, room_.v0, "crafting_table");
                below(4, 1, room_.v0, p_.facing("furnace", Side::back, "lit=false"));
                for (int a = 5; a < 8; ++a) {
                    below(a, 1, room_.v0, "bookshelf");
                    below(a, 2, room_.v0, "bookshelf");
                }
                below(2, 1, mid, "red_carpet");
                below(3, 1, mid, "red_carpet");
                below(1, 1, mid, p_.stairs("oak", across(out)));
                below(4, 1, mid, "oak_slab[type=top]");
                below(4, 2, mid, "candle[candles=2,lit=true,waterlogged=false]");
                for (int b = -2; b <= 2; ++b) {  // a kitchen garden round a sunken barrel of water
                    for (int a = -2; a <= 2; ++a) {
                        const int u = static_cast<int>(court_.u) + a, v = static_cast<int>(court_.v) + b;
                        if (!p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                            continue;
                        }
                        if (a == 0 && b == 0) {
                            p_.put(u, p_.top(u, v), v, "water[level=0]");
                            garden_ = true;
                        }
                    }
                }
                if (garden_) {
                    static constexpr std::array kCrops{"potatoes[age=7]", "carrots[age=7]", "beetroots[age=3]"};
                    const int g = p_.top(static_cast<int>(court_.u), static_cast<int>(court_.v));
                    for (int b = -2; b <= 2; ++b) {
                        for (int a = -2; a <= 2; ++a) {
                            const int u = static_cast<int>(court_.u) + a, v = static_cast<int>(court_.v) + b;
                            if ((a != 0 || b != 0) && p_.cover(u, v) == Cover::free) {
                                p_.set_top(u, v, g, Mix(p_.id("farmland[moisture=7]")), subsoil(p_));
                                p_.put(u, g + 1, v, kCrops[static_cast<std::size_t>(b + 2) % 3]);
                            }
                            p_.mark(u, v, Cover::planted);
                        }
                    }
                }
                break;
            case Story::treasure_hunt:  // a hole through the far wall, and what they were looking for behind it
                for (int a = 1; a <= 5; ++a) {
                    for (int b = -2; b <= 2; ++b) {
                        const int u = far_ - du(out) * (a + 1), v = mid + b;
                        if (u < 2 || u > W_ - 3) {
                            continue;
                        }
                        for (int h = 0; h <= 4; ++h) {
                            p_.put(u, floor_ + h, v, h == 0 || h == 4 || std::abs(b) == 2 || a == 5 ? stone_.low : Mix(air));
                        }
                    }
                }
                for (int h = 1; h <= 2; ++h) {
                    p_.put(far_ - du(out), floor_ + h, mid, air);
                    p_.put(far_ - du(out) * 2, floor_ + h, mid, air);
                }
                for (int a = 2; a <= 4; ++a) {
                    const int u = far_ - du(out) * (a + 1);
                    if (u > 2 && u < W_ - 3) {
                        p_.put(u, floor_ + 1, mid - 1, a % 2 == 0 ? std::string("gold_block") : p_.facing("chest", Side::back, "type=single,waterlogged=false"));
                        p_.put(u, floor_ + 1, mid + 1, a % 2 == 0 ? "raw_gold_block" : "decorated_pot[cracked=false,facing=north,waterlogged=false]");
                    }
                }
                below(1, 1, mid + 2, "cobblestone");
                below(2, 1, mid + 2, "cobblestone_slab[type=bottom]");
                below(1, 1, mid - 2, "barrel[facing=up,open=false]");
                below(1, 2, mid - 2, "lantern[hanging=false]");
                tent(-2, -2, "orange");
                tent(3, -1, "cyan");
                above(0, 1, 4, "barrel[facing=up,open=false]");
                break;
            case Story::last_stand:  // a barricade across the cellar, and those who held it
                for (int v = room_.v0; v <= room_.v1; ++v) {
                    if (v != room_.v1 - 1) {
                        below(6, 1, v, v % 3 == 0 ? "barrel[facing=up,open=false]" : "spruce_planks");
                        below(6, 2, v, v % 2 == 0 ? "spruce_fence" : v % 3 == 0 ? "spruce_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]" : "air");
                    }
                }
                for (const int v : {room_.v0 + 1, mid, room_.v1 - 1}) {
                    below(v == mid ? 1 : 3, 1, v, "bone_block[axis=y]");
                    below(v == mid ? 1 : 3, 2, v, std::format("skeleton_skull[rotation={}]", v % 16));
                }
                below(0, 1, mid, "polished_blackstone");
                below(0, 2, mid, "red_banner[rotation=4]");
                for (int a = -3; a <= 3; ++a) {
                    above(a, 1, a % 2, a % 2 == 0 ? "spruce_fence" : "stripped_spruce_log[axis=x]");
                }
                break;
            case Story::feast:  // a wedding nobody finished
                for (int a = 2; a <= 9; ++a) {
                    below(a, 1, mid, "dark_oak_slab[type=top]");
                    below(a, 2, mid, a == 2 ? "cake[bites=2]" : a % 3 == 0 ? "candle[candles=3,lit=true,waterlogged=false]" : a % 3 == 1 ? "light_weighted_pressure_plate[power=0]" : "potted_wither_rose");
                    if (a % 2 == 0) {
                        below(a, 1, mid - 1, p_.stairs("dark_oak", Side::front));
                        below(a, 1, mid + 1, p_.stairs("dark_oak", Side::back));
                    }
                }
                below(0, 1, mid, p_.stairs("polished_blackstone", across(out)));
                below(0, 1, mid + 1, p_.stairs("polished_blackstone", across(out)));
                below(0, 2, mid - 2, "white_banner[rotation=4]");
                below(0, 1, mid - 2, "chiseled_stone_bricks");
                for (int a = -4; a <= 4; ++a) {
                    above(a, 1, 0, a % 2 == 0 ? "rose_bush[half=lower]" : "white_tulip");
                    above(a, 2, 0, a % 2 == 0 ? "rose_bush[half=upper]" : "air");
                }
                break;
            case Story::dragon: dragon(); break;
            case Story::alchemist:  // crystals have grown through the floor
                below(0, 1, room_.v0 + 1, "brewing_stand[has_bottle_0=true,has_bottle_1=false,has_bottle_2=true]");
                below(0, 1, room_.v0 + 2, "water_cauldron[level=2]");
                below(0, 1, room_.v1 - 1, p_.facing("lectern", out, "has_book=false,powered=false"));
                below(3, 1, room_.v1, "bookshelf");
                below(3, 2, room_.v1, "bookshelf");
                below(4, 1, room_.v1, "bookshelf");
                for (int b = -3; b <= 3; ++b) {
                    for (int a = -3; a <= 3; ++a) {
                        const double d = std::hypot(a, b);
                        if (d < 3.2 && unit_at(age_, a, 5, b) < 1.1 - d / 3.4) {
                            const int high = std::max(0, 3 - static_cast<int>(d * 1.3));
                            for (int h = 0; h <= high && h < 4; ++h) {
                                below(5 + a, h, mid + b, "amethyst_block");
                            }
                            if (high < 3 && unit_at(age_, a, 6, b) < 0.6) {
                                below(5 + a, high + 1, mid + b, "amethyst_cluster[facing=up,waterlogged=false]");
                            }
                        }
                    }
                }
                for (int i = 0; i < 9; ++i) {
                    above(rng_.pick(-3, 3), 1, rng_.pick(-3, 3), i % 3 == 0 ? "amethyst_block" : "allium");
                }
                break;
            case Story::tomb:  // the last lord, with a light still burning
                for (int a = 2; a <= 4; ++a) {
                    below(a, 1, mid, "chiseled_stone_bricks");
                    below(a, 2, mid, "smooth_quartz_slab[type=bottom]");
                    for (const int b : {-1, 1}) {
                        below(a, 1, mid + b, p_.stairs("smooth_quartz", b < 0 ? Side::back : Side::front));
                    }
                }
                for (const int b : {-2, 2}) {
                    below(1, 1, mid + b, "polished_deepslate_wall");
                    below(1, 2, mid + b, "soul_lantern[hanging=false,waterlogged=false]");
                    below(5, 1, mid + b, "candle[candles=4,lit=true,waterlogged=false]");
                }
                below(0, 1, mid, "polished_diorite");
                below(0, 2, mid, "polished_diorite");
                below(0, 3, mid, p_.facing("chiseled_bookshelf", out, "slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=true,slot_5_occupied=false"));
                for (int i = 0; i < 8; ++i) {  // graves in the court
                    const int a = -4 + 3 * (i % 4), b = i < 4 ? -2 : 2;
                    if (above(a, 1, b, rng_.chance(0.7) ? stone_.family + "_wall" : stone_.family + "_slab[type=bottom]")) {
                        above(a, 1, b - 1, "wither_rose");
                    }
                }
                break;
            case Story::dig: {  // a dig, with its trench, tables and labelled finds
                const int u0 = static_cast<int>(court_.u) - 3, v0 = static_cast<int>(court_.v) - 3;
                for (int b = 0; b <= 6; ++b) {
                    for (int a = 0; a <= 6; ++a) {
                        const bool edge = a == 0 || b == 0 || a == 6 || b == 6;
                        const int u = u0 + a, v = v0 + b;
                        if (p_.cover(u, v) != Cover::free) {
                            continue;
                        }
                        const int g = p_.top(u, v);
                        if (edge) {
                            p_.put(u, g + 1, v, (a % 6 == 0) == (b % 6 == 0) ? "birch_fence" : (a + b) % 2 == 0 ? "birch_slab[type=bottom]" : "air");
                        } else {
                            const bool deep = a > 3 || b > 3;
                            p_.set_top(u, v, g - (deep ? 2 : 1), p_.world().mix({{"coarse_dirt", 2}, {"packed_mud", 1}, {"clay", 1}}), subsoil(p_));
                            if (unit_at(age_, a, 2, b) < 0.22) {
                                p_.put(u, p_.top(u, v) + 1, v, a % 2 == 0 ? "decorated_pot[cracked=true,facing=north,waterlogged=false]" : "bone_block[axis=x]");
                            }
                        }
                        p_.mark(u, v, Cover::planted);
                    }
                }
                for (int a = 1; a <= 7; ++a) {
                    below(a, 1, room_.v0, "birch_slab[type=top]");
                    below(a, 2, room_.v0, a % 3 == 0 ? "decorated_pot[cracked=false,facing=north,waterlogged=false]" : a % 3 == 1 ? "skeleton_skull[rotation=8]" : "lantern[hanging=false]");
                }
                below(1, 1, room_.v1, "cartography_table");
                below(2, 1, room_.v1, p_.facing("chest", Side::front, "type=single,waterlogged=false"));
                break;
            }
            case Story::siege: {  // the engine that made the breach still stands outside it
                const int u = static_cast<int>(court_.u), v = static_cast<int>(court_.v), g = p_.top(u, v);
                for (int a = -2; a <= 2; ++a) {
                    for (const int b : {-1, 1}) {
                        above(a, 1, b, "stripped_spruce_log[axis=x]");
                    }
                }
                for (int h = 2; h <= 5; ++h) {
                    for (const int b : {-1, 1}) {
                        above(0, h, b, "stripped_spruce_log[axis=y]");
                    }
                }
                if (p_.get(u, g + 5, v - 1) != air && p_.get(u, g + 5, v + 1) != air) {
                    p_.put(u, g + 5, v, "stripped_spruce_log[axis=y]");
                    beam(p_, {u - 3.0, g + 3.0, v + 0.0}, {u + 3.0, g + 8.0, v + 0.0}, Mix(p_.id("spruce_fence")));
                    beam(p_, {u - 3.0, g + 2.0, v + 0.0}, {u - 3.0, g + 2.0, v + 0.0}, Mix(p_.id("cobblestone")));
                    beam(p_, {u - 1.0, g + 4.0, v + 0.0}, {u + 1.0, g + 6.0, v + 0.0}, Mix(p_.id("stripped_spruce_wood[axis=y]")));
                }
                for (int i = 0; i < 6; ++i) {
                    above(rng_.pick(-4, 4), 1, rng_.pick(2, 4), "mossy_cobblestone");
                }
                for (int a = 1; a <= 6; ++a) {
                    below(a, 1, room_.v0, a % 2 == 0 ? "cobblestone" : "target");
                    below(a, 1, room_.v1, p_.facing("barrel", Side::front, "open=false"));
                }
                break;
            }
        }
    }

    // Bones across the court: a skull, a spine and ribs, half sunk into the ground.
    void dragon() {
        const double angle = rng_.range(0, 6.28);
        const double au = std::cos(angle), av = std::sin(angle);
        const BlockId bone = p_.id("bone_block[axis=y]"), quartz = p_.id("bone_block[axis=x]");
        const auto dot = [&](double u, double h, double v, BlockId what) {
            const int bu = static_cast<int>(std::lround(u)), bv = static_cast<int>(std::lround(v));
            if (p_.inside(bu, bv) && bu > 1 && bv > 1 && bu < W_ - 2 && bv < D_ - 2) {
                p_.put_if_air(bu, p_.top(bu, bv) + static_cast<int>(std::lround(h)), bv, what);
                if (p_.cover(bu, bv) == Cover::free) {
                    p_.mark(bu, bv, Cover::planted);
                }
            }
        };
        const double long_half = court_small_ ? 6 : 10;
        for (double t = -long_half; t <= long_half; t += 0.4) {
            const double sway = 2 * std::sin(t * 0.35), u = court_.u + au * t - av * sway, v = court_.v + av * t + au * sway;
            const double high = 1 + 2.6 * std::max(0.0, std::cos(t / long_half * 1.5));
            for (double h = 1; h <= high; h += 1) {
                if (h > high - 1) {
                    dot(u, h, v, quartz);
                }
            }
            if (std::abs(std::fmod(std::abs(t), 2.4)) < 0.3 && std::abs(t) < long_half * 0.6) {
                for (const int side : {-1, 1}) {
                    for (double s = 0; s <= 3.6; s += 0.4) {
                        dot(u - av * side * s, std::max(1.0, high - s * s * 0.24), v + au * side * s, bone);
                    }
                }
            }
        }
        const double hu = court_.u + au * (long_half + 2), hv = court_.v + av * (long_half + 2);
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                for (int h = 1; h <= 3; ++h) {
                    if (std::hypot(a, b, h - 2) < 2.3 && !(h == 2 && std::abs(a) + std::abs(b) == 2)) {
                        dot(hu + a, h, hv + b, bone);
                    }
                }
            }
        }
        const Mix scorched = p_.world().mix({{"blackstone", 1}, {"coarse_dirt", 3}, {"podzol[snowy=false]", 2}, {"tuff", 1}});
        for (int b = -12; b <= 12; ++b) {
            for (int a = -12; a <= 12; ++a) {
                const int u = static_cast<int>(court_.u) + a, v = static_cast<int>(court_.v) + b;
                if (std::hypot(a, b) < 7 + 7 * noise(u, v, 3) && (p_.cover(u, v) == Cover::free || p_.cover(u, v) == Cover::planted) && p_.inside(u, v)) {
                    p_.put(u, p_.top(u, v), v, scorched);
                }
            }
        }
        const int mid = room_.mid_v();
        for (int a = 1; a <= 3; ++a) {  // what it guarded
            for (int b = -2; b <= 2; ++b) {
                if (unit_at(age_, a, 4, b) < 0.6) {
                    below(a, 1, mid + b, unit_at(age_, a, 5, b) < 0.35 ? "gold_block" : "decorated_pot[cracked=false,facing=north,waterlogged=false]");
                }
            }
        }
        below(1, 1, mid, "gold_block");
        below(1, 2, mid, "dragon_egg");
    }

    Plot p_;
    Rng rng_;
    Stone stone_;
    int W_, D_;
    double decay_;
    std::uint64_t age_;
    Layout layout_{};
    Story story_{};
    double cu_ = 0, cv_ = 0;
    P2 gate_{};      // where the way in reaches the walls
    P2 court_{};     // a free place for the story
    P2 cellar_{};    // the top of the steps down
    int cellar_top_ = 0;
    bool court_small_ = false, garden_ = false;
    Rect2 room_{};
    int floor_ = 0, far_ = 0;
    std::vector<P2> breaches_;
    std::vector<std::function<void()>> kept_open_;  // ways through, cleared once everything has fallen
};

}  // namespace

void build_castle_ruin(World& world, const Atlas& atlas, const Site& site) { Ruin(world, atlas, site).build(); }
