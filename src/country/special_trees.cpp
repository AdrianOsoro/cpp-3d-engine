// A village in the crowns of seven giant trees. One climbs a stair round the first trunk and then never needs the ground:
// rope bridges lead from house to house, and a ladder to a nest above the leaves.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kTrunk = 2.3, kWall = 5.2, kDeck = 7.4;

struct Giant {
    int u, v, deck;  // the height of its platform
};

class TreeVillage {
public:
    TreeVillage(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "tree village"), rng_(stream_seed(p_.seed(), "layout")), cu_(p_.width() / 2) {
        const bool jungle = rng_.chance(0.4);
        bark_ = jungle ? world.mix({{"jungle_wood[axis=y]", 5}, {"spruce_wood[axis=y]", 1}}) : world.mix({{"dark_oak_wood[axis=y]", 3}, {"spruce_wood[axis=y]", 2}, {"oak_wood[axis=y]", 1}});
        leaf_ = jungle ? world.mix({{"jungle_leaves[persistent=true]", 5}, {"oak_leaves[persistent=true]", 1}}) : world.mix({{"oak_leaves[persistent=true]", 5}, {"dark_oak_leaves[persistent=true]", 2}, {"azalea_leaves[persistent=true]", 1}});
        static constexpr std::array<std::array<int, 3>, 7> kPlaces{{{0, 27, 13}, {-25, 36, 15}, {-24, 64, 17}, {1, 53, 15}, {25, 41, 17}, {24, 68, 19}, {-1, 79, 18}}};
        for (const auto& [a, v, deck] : kPlaces) {
            giants_.push_back({cu_ + a + rng_.pick(-2, 2), v + rng_.pick(-1, 1), deck + rng_.pick(0, 1)});
        }
    }

    void build() {
        for (std::size_t i = 0; i < giants_.size(); ++i) {
            giant(giants_[i], i);
        }
        for (std::size_t i = 0; i < giants_.size(); ++i) {
            deck(giants_[i]);
            hut(giants_[i], i);
        }
        for (const auto& [a, b] : {std::pair{0, 1}, {1, 2}, {0, 3}, {3, 4}, {4, 5}, {2, 6}, {5, 6}, {0, 4}, {2, 3}}) {
            bridge(giants_[static_cast<std::size_t>(a)], giants_[static_cast<std::size_t>(b)]);
        }
        const Giant& first = giants_.front();
        spiral(p_, first.u, first.v, 4.9, 1, first.deck + 1, -1.9, "spruce_slab");
        nest(giants_[5]);
        ground();
        build_drive(p_, cu_, 2.0, gravel_path(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    void giant(const Giant& g, std::size_t which) {
        const int tall = g.deck + 17;
        const double turn = rng_.range(0, 6.28);
        for (int h = 0; h <= tall; ++h) {
            // The trunk spreads into roots at its foot.
            const double t = static_cast<double>(h) / tall, spread = 2.4 * std::exp(-h / 2.2);
            const int reach = 6;
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    const double angle = std::atan2(b, a) + turn, d = std::hypot(a, b);
                    if (d <= kTrunk * (1 - 0.35 * t) + 0.2 + spread * std::max(0.0, std::cos(angle * 5))) {
                        p_.put(g.u + a, h, g.v + b, bark_);
                        if (h <= 1) {
                            p_.mark(g.u + a, g.v + b, Cover::built);
                        }
                    }
                }
            }
        }
        // Boughs with a cloud of leaves on each.
        for (int i = 0; i < 7; ++i) {
            const double a = turn + i * 0.9 + rng_.range(-0.15, 0.15), out = i == 6 ? 0 : rng_.range(5.5, 8.5), h = g.deck + (i == 6 ? 19 : rng_.range(11.5, 16.0));
            const P3 end{g.u + std::cos(a) * out, h, g.v + std::sin(a) * out};
            for (const double shift : {0.0, 1.0}) {
                beam(p_, {g.u + shift, h - 5, static_cast<double>(g.v)}, {end.u + shift, end.h, end.v}, bark_);
            }
            const double r = rng_.range(4.6, 6.2);
            for (int k = -4; k <= 5; ++k) {
                for (int b = -7; b <= 7; ++b) {
                    for (int c = -7; c <= 7; ++c) {
                        const double d = std::hypot(b / r, c / r, k / (r * 0.62)) + 0.35 * (unit_at(p_.seed() ^ which, g.u + b, k + i * 20, g.v + c) - 0.5);
                        if (d < 1) {
                            p_.put_if_air(static_cast<int>(std::lround(end.u)) + b, static_cast<int>(std::lround(end.h)) + k, static_cast<int>(std::lround(end.v)) + c, leaf_);
                        }
                    }
                }
            }
        }
    }

    void deck(const Giant& g) {
        const Mix boards = w().mix({{"spruce_planks", 3}, {"oak_planks", 1}});
        for (int b = -9; b <= 9; ++b) {
            for (int a = -9; a <= 9; ++a) {
                const double d = std::hypot(a, b);
                if (d > kTrunk && d <= kDeck) {
                    p_.put(g.u + a, g.deck, g.v + b, boards);
                    for (int k = 1; k <= 8; ++k) {
                        p_.put(g.u + a, g.deck + k, g.v + b, air);
                    }
                    if (d > kDeck - 1.0) {
                        p_.put(g.u + a, g.deck + 1, g.v + b, "spruce_fence");
                    }
                }
            }
        }
        for (int i = 0; i < 8; ++i) {
            const double a = i * std::numbers::pi / 4;
            beam(p_, {g.u + std::cos(a) * 2, g.deck - 5.0, g.v + std::sin(a) * 2}, {g.u + std::cos(a) * 6.4, g.deck - 1.0, g.v + std::sin(a) * 6.4}, Mix(p_.id("stripped_spruce_wood[axis=y]")));
        }
        for (const double a : {0.8, 2.4, 3.9, 5.5}) {
            const int u = static_cast<int>(std::lround(g.u + std::cos(a) * 6.8)), v = static_cast<int>(std::lround(g.v + std::sin(a) * 6.8));
            p_.put(u, g.deck + 1, v, "spruce_fence");
            p_.put(u, g.deck + 2, v, "lantern[hanging=false]");
        }
    }

    // Round the trunk, with a pointed roof. The first tree has an open hall instead, where the stair comes up.
    void hut(const Giant& g, std::size_t i) {
        const bool open = i == 0;
        static constexpr std::array<std::string_view, 4> kRoofs{"red", "green", "orange", "cyan"};
        const Mix shingles = w().mix({{"dark_oak_planks", 3}, {"spruce_planks", 1}}), wall = w().mix({{"stripped_oak_wood[axis=y]", 2}, {"birch_planks", 1}, {"oak_planks", 2}});
        const int f = g.deck;
        for (int b = -7; b <= 7; ++b) {
            for (int a = -7; a <= 7; ++a) {
                const double d = std::hypot(a, b), angle = std::atan2(b, a);
                if (d <= kTrunk || d > 7.2) {
                    continue;
                }
                const bool rim = d > kWall - 0.95 && d <= kWall;
                const bool post = std::abs(std::remainder(angle, std::numbers::pi / 4)) * d < 0.55;
                for (int k = 1; k <= 4 && rim; ++k) {
                    if (open) {
                        if (post) {
                            p_.put(g.u + a, f + k, g.v + b, "stripped_spruce_log[axis=y]");
                        }
                    } else {
                        p_.put(g.u + a, f + k, g.v + b, k == 2 && !post && (a + b) % 2 == 0 ? Mix(p_.id("glass_pane")) : post ? Mix(p_.id("stripped_spruce_log[axis=y]")) : wall);
                    }
                }
                // A roof that starts beyond the wall and climbs to the trunk.
                const int h = f + 4 + static_cast<int>(std::lround((6.4 - d) * 1.25));
                if (d <= 6.6) {
                    for (int k = std::max(f + 4, h - 1); k <= h; ++k) {
                        p_.put(g.u + a, k, g.v + b, d > 5.6 ? Mix(p_.id(std::string(kRoofs[(i + p_.seed() % 4) % 4]) + "_terracotta")) : shingles);
                    }
                }
            }
        }
        if (open) {
            for (const double a : {0.4, 3.4}) {
                p_.put(g.u + static_cast<int>(std::lround(std::cos(a) * 4)), f + 5, g.v + static_cast<int>(std::lround(std::sin(a) * 4)), "lantern[hanging=true]");
            }
            return;
        }
        // Two doors, front and back.
        for (const Side side : {Side::front, Side::back}) {
            const int v = g.v + dv(side) * 5;
            for (int k = 1; k <= 3; ++k) {
                for (int b = 4; b <= 5; ++b) {
                    if (b == 5 || std::hypot(0, b) > kWall - 1) {
                        p_.put(g.u, f + k, g.v + dv(side) * b, k == 3 ? "stripped_spruce_log[axis=y]" : "air");
                    }
                }
            }
            p_.door(g.u, f + 1, v, across(side), "spruce");
            for (const int a : {-1, 1}) {
                p_.fill(g.u + a, f + 1, v, g.u + a, f + 3, v, "stripped_spruce_log[axis=y]");
            }
        }
        // What is inside depends on who lives there.
        const int left = g.u - 4, right = g.u + 4;
        p_.put(left, f + 3, g.v, "lantern[hanging=false]");
        p_.put(left, f + 2, g.v, "bookshelf");
        p_.put(left, f + 1, g.v, i == 3 ? "crafting_table" : "bookshelf");
        switch (i) {
            case 1:
            case 4:
            case 5:
                p_.bed(right, f + 1, g.v, Side::back, i == 1 ? "green" : i == 4 ? "yellow" : "light_blue");
                p_.put(right, f + 1, g.v - 1, "barrel[facing=up,open=false]");
                p_.put(right, f + 2, g.v - 1, "lantern[hanging=false]");
                break;
            case 2:  // the school
                p_.put(right, f + 1, g.v, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
                p_.put(right, f + 1, g.v + 1, p_.stairs("oak", Side::right));
                p_.put(right, f + 1, g.v - 1, p_.stairs("oak", Side::right));
                break;
            case 3:  // the kitchen for all
                p_.put(right, f + 1, g.v, p_.facing("smoker", Side::left, "lit=false"));
                p_.put(right, f + 1, g.v + 1, "water_cauldron[level=3]");
                p_.put(right, f + 1, g.v - 1, "barrel[facing=up,open=false]");
                break;
            default:
                p_.put(right, f + 1, g.v, p_.facing("chest", Side::left, "type=single,waterlogged=false"));
                p_.put(right, f + 1, g.v + 1, "loom[facing=west]");
        }
    }

    // Planks on ropes between two platforms, sagging a little.
    void bridge(const Giant& a, const Giant& b) {
        const double length = std::hypot(b.u - a.u, b.v - a.v), cu = (b.u - a.u) / length, cv = (b.v - a.v) / length;
        const double from = kDeck - 1.4, to = length - kDeck + 1.4, sag = std::max(0.4, (to - from) * 0.07);
        const int steps = static_cast<int>((to - from) * 4);
        struct Cell {
            int u, v, half;
            bool rail;
        };
        std::vector<Cell> cells;
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i <= steps; ++i) {
                const double t = static_cast<double>(i) / steps, at = lerp(from, to, t);
                const double h = lerp(a.deck + 1.0, b.deck + 1.0, smoothstep(0.02, 0.98, t)) - sag * 4 * t * (1 - t);
                const int half = static_cast<int>(std::lround(h * 2));  // where feet stand, in half blocks
                for (double off = pass == 0 ? 1.5 : -1.0; off <= (pass == 0 ? 2.1 : 1.0); off += 0.5) {
                    for (const double side : {-1.0, 1.0}) {
                        const int u = static_cast<int>(std::lround(a.u + cu * at - cv * off * side)), v = static_cast<int>(std::lround(a.v + cv * at + cu * off * side));
                        const auto same = std::ranges::find_if(cells, [&](const Cell& c) { return c.u == u && c.v == v; });
                        if (same == cells.end()) {
                            cells.push_back({u, v, half, pass == 0});
                        } else if (pass == 1) {
                            same->rail = false;
                        }
                    }
                }
            }
        }
        for (const Cell& c : cells) {
            const double da = std::hypot(c.u - a.u, c.v - a.v), db = std::hypot(c.u - b.u, c.v - b.v);
            const bool on_deck = da <= kDeck || db <= kDeck;
            if (on_deck && c.rail) {
                continue;
            }
            const int h = (c.half - 1) >> 1;  // the block that carries the feet
            for (int k = 1; k <= 3; ++k) {
                p_.put(c.u, h + k, c.v, air);
            }
            if (on_deck) {
                continue;
            }
            p_.put(c.u, h, c.v, c.half % 2 != 0 ? "spruce_slab[type=bottom]" : "spruce_slab[type=top]");
            if (c.rail) {
                p_.put(c.u, h, c.v, "spruce_planks");
                p_.put(c.u, h + 1, c.v, "oak_fence");
            }
        }
        // A pair of lanterns halfway.
        const double mid = (from + to) / 2;
        for (const double side : {-1.8, 1.8}) {
            const int u = static_cast<int>(std::lround(a.u + cu * mid - cv * side)), v = static_cast<int>(std::lround(a.v + cv * mid + cu * side));
            for (int h = std::min(a.deck, b.deck) - 4; h <= std::max(a.deck, b.deck) + 2; ++h) {
                if (p_.get(u, h, v) == p_.id("oak_fence") && p_.get(u, h + 1, v) == air) {
                    p_.put(u, h + 1, v, "lantern[hanging=false]");
                    break;
                }
            }
        }
    }

    // Above the leaves: a ladder up the trunk to a small round floor with a rail.
    void nest(const Giant& g) {
        const int from = g.deck + 1, top = g.deck + 26, v = g.v + 3;
        for (int h = from; h <= top; ++h) {
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    if (std::hypot(a, b) <= kTrunk && (h > g.deck + 8 || p_.get(g.u + a, h, g.v + b) == air)) {
                        p_.put(g.u + a, h, g.v + b, bark_);
                    }
                }
            }
            for (int a = -1; a <= 1; ++a) {
                if (h > g.deck + 9 || a == 0) {
                    p_.put(g.u + a, h, v, air);
                    p_.put(g.u + a, h, v + 1, h > g.deck + 9 || p_.get(g.u + a, h, v + 1) == air ? BlockId(air) : p_.get(g.u + a, h, v + 1));
                }
            }
        }
        for (int b = -5; b <= 5; ++b) {
            for (int a = -5; a <= 5; ++a) {
                const double d = std::hypot(a, b);
                if (d <= 4.6) {
                    p_.put(g.u + a, top, g.v + b, "spruce_planks");
                    for (int k = 1; k <= 5; ++k) {
                        p_.put(g.u + a, top + k, g.v + b, air);
                    }
                    if (d > 3.7) {
                        p_.put(g.u + a, top + 1, g.v + b, "spruce_fence");
                    }
                    p_.put(g.u + a, top + 5, g.v + b, d < 3.2 ? "dark_oak_planks" : "dark_oak_slab[type=bottom]");
                }
            }
        }
        for (const auto& [a, b] : {std::pair{3, 2}, {-3, 2}, {3, -2}, {-3, -2}}) {
            p_.fill(g.u + a, top + 1, g.v + b, g.u + a, top + 4, g.v + b, "spruce_log[axis=y]");
        }
        ladder(p_, g.u, v, from, top, Side::front);
        p_.put(g.u - 2, top + 1, g.v, p_.facing("chest", Side::right, "type=single,waterlogged=false"));
        p_.put(g.u + 2, top + 1, g.v, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        p_.put(g.u, top + 4, g.v, "lantern[hanging=true]");
    }

    // Below, the forest floor: a path, a fire with logs to sit on, ferns, and mushrooms where little light falls.
    void ground() {
        const Paving path = gravel_path(w());
        const Giant& first = giants_.front();
        pave(p_, {cu_ - 1, 0, cu_ + 1, 14}, path);
        // The stair begins on this side of the trunk.
        const double from = -1.9;
        pave_along(p_, curve(std::vector<P2>{{static_cast<double>(cu_), 13}, {first.u + std::cos(from) * 8, first.v + std::sin(from) * 8}, {first.u + std::cos(from) * 4.4, first.v + std::sin(from) * 4.4}}), 1.3, path);
        car_park(p_, {cu_ + 6, 1, cu_ + 36, 15}, 0.5, rng_);
        pave(p_, {cu_ + 2, 6, cu_ + 6, 9}, path);
        campfire_ring(p_, cu_ - 12, 21, rng_);
        const Mix floor = w().mix({{"podzol[snowy=false]", 3}, {"moss_block", 2}, {"grass_block[snowy=false]", 3}, {"coarse_dirt", 1}});
        for (int v = 16; v < p_.depth(); ++v) {
            for (int u = 0; u < p_.width(); ++u) {
                if (p_.cover(u, v) == Cover::free) {
                    p_.put(u, 0, v, floor);
                    if (const double roll = unit_at(p_.seed(), u, 3, v); roll < 0.16 && p_.get(u, 1, v) == air) {
                        p_.put(u, 1, v, roll < 0.09 ? "fern" : "moss_carpet");
                    }
                }
            }
        }
        for (const Giant& g : giants_) {
            const int u = g.u + 7, v = g.v - 3;
            if (p_.cover(u, v) == Cover::free) {
                lamp(p_, u, v, "spruce_fence", 2);
            }
        }
        plant_rest(p_, 0.25, 0.1, 0.02);
    }

    Plot p_;
    Rng rng_;
    int cu_;
    Mix bark_{air}, leaf_{air};
    std::vector<Giant> giants_;
};

}  // namespace
}  // namespace special

void build_tree_village(World& world, const Atlas& atlas, const Site& site) { special::TreeVillage(world, atlas, site).build(); }
