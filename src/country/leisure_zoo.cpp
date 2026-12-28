// A zoo. Its plan depends on nothing but the site, so that whoever brings the animals can ask where they belong.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

enum class Exhibit { savanna, sniffer_wood, aviary, reptiles, farm, rainforest, penguins, bamboo, aquarium, cafe };
struct Part {
    Exhibit what;
    Rect2 r;
    Side view;  // where the visitors come from
};

struct Plan {
    Rect2 loop;  // the middle line of the main walk
    std::vector<Part> parts;
};

constexpr int kGate = 26;      // the wall between car park and zoo
constexpr int kPit = 3;        // how far open enclosures lie below the walks: more than any animal can jump
constexpr std::string_view kName = "zoo";

Plan plan_of(const Placing& at) {
    const int W = at.width(), D = at.depth();
    // Two exhibits of one size may trade places.
    const bool swap = (at.seed() >> 8 & 1) != 0;
    if (W >= D) {
        const int right = W - 5, back = D - 5, walk = back - 33;
        const Exhibit a = swap ? Exhibit::savanna : Exhibit::sniffer_wood, b = swap ? Exhibit::sniffer_wood : Exhibit::savanna;
        return {{37, kGate + 14, W - 38, walk},
                {{Exhibit::aviary, {5, kGate + 5, 31, kGate + 37}, Side::right},
                 {Exhibit::reptiles, {5, kGate + 43, 31, back}, Side::right},
                 {Exhibit::farm, {right - 26, kGate + 5, right, kGate + 37}, Side::left},
                 {Exhibit::rainforest, {right - 26, kGate + 43, right, back}, Side::left},
                 {a, {36, walk + 6, W / 2 - 3, back}, Side::front},
                 {b, {W / 2 + 3, walk + 6, W - 37, back}, Side::front},
                 {swap ? Exhibit::bamboo : Exhibit::penguins, {43, kGate + 20, 67, walk - 5}, Side::front},
                 {Exhibit::aquarium, {W / 2 - 16, kGate + 20, W / 2 + 16, walk - 5}, Side::front},
                 {swap ? Exhibit::penguins : Exhibit::bamboo, {W - 68, kGate + 20, W - 44, walk - 5}, Side::front}}};
    }
    const int right = W - 5, back = D - 5, walk = back - 33;
    return {{36, kGate + 14, W - 37, walk},
            {{Exhibit::aviary, {5, kGate + 5, 30, kGate + 37}, Side::right},
             {swap ? Exhibit::farm : Exhibit::reptiles, {5, kGate + 43, 30, kGate + 73}, Side::right},
             {Exhibit::penguins, {5, kGate + 79, 30, walk + 1}, Side::right},
             {swap ? Exhibit::reptiles : Exhibit::farm, {right - 25, kGate + 5, right, kGate + 37}, Side::left},
             {Exhibit::rainforest, {right - 25, kGate + 43, right, kGate + 79}, Side::left},
             {Exhibit::bamboo, {right - 25, kGate + 85, right, walk + 1}, Side::left},
             {Exhibit::savanna, {5, walk + 6, W / 2 - 3, back}, Side::front},
             {Exhibit::sniffer_wood, {W / 2 + 3, walk + 6, right, back}, Side::front},
             {Exhibit::aquarium, {42, kGate + 20, W - 43, kGate + 46}, Side::front},
             {Exhibit::cafe, {42, kGate + 53, W - 43, walk - 6}, Side::front}}};
}

// The pens of the petting farm, two rows of two behind the barn.
std::array<Rect2, 4> pens(const Rect2& r) {
    const int mu = r.mid_u(), v = r.v0 + 13, mv = (v + r.v1) / 2;
    return {Rect2{r.u0, v, mu - 2, mv - 1}, {mu + 2, v, r.u1, mv - 1}, {r.u0, mv + 1, mu - 2, r.v1}, {mu + 2, mv + 1, r.u1, r.v1}};
}
// The water of the penguin pool, and of the aquarium's tank.
Rect2 pool_of(const Rect2& r) { return {r.u0 + 3, r.v0 + 5, r.u1 - 3, r.v1 - 9}; }
Rect2 tank_of(const Rect2& r) { return {r.u0 + 6, r.v0 + 6, r.u1 - 6, r.v1 - 5}; }

struct Home {
    std::string_view animal;
    int count;
    Rect2 r;
    int feet;  // above the ground's top block
    bool wet;
};

std::vector<Home> homes_of(const Part& part) {
    const Rect2 r = part.r, in = r.inset(2);
    switch (part.what) {
        case Exhibit::savanna: return {{"camel", 4, {in.u0, in.v0, r.mid_u(), in.v1}, 1 - kPit, false}, {"armadillo", 4, {r.mid_u() + 1, in.v0, in.u1, in.v1}, 1 - kPit, false}};
        case Exhibit::sniffer_wood: return {{"sniffer", 3, in, 1 - kPit, false}, {"fox", 3, in, 1 - kPit, false}};
        case Exhibit::bamboo: return {{"panda", 3, in, 1 - kPit, false}};
        case Exhibit::aviary: return {{"parrot", 12, r.inset(6), 1, false}};
        case Exhibit::rainforest: return {{"ocelot", 3, r.inset(6), 1, false}, {"parrot", 5, r.inset(6), 1, false}, {"frog", 4, r.inset(6), 1, false}};
        case Exhibit::reptiles: return {{"turtle", 4, {r.u0 + 2, r.v1 - 10, r.u1 - 2, r.v1 - 2}, 1 - kPit, false}};
        case Exhibit::penguins: return {{"polar_bear", 2, {r.u0 + 2, r.v1 - 6, r.u1 - 2, r.v1 - 2}, 1 - kPit, false}, {"salmon", 8, pool_of(r).inset(1), -1, true}};
        case Exhibit::aquarium: {
            const Rect2 t = tank_of(r).inset(1);
            return {{"tropical_fish", 12, {t.u0, t.v0, r.mid_u() - 4, t.v1}, 3, true}, {"dolphin", 3, {r.mid_u() + 4, t.v0, t.u1, t.v1}, 3, true}};
        }
        case Exhibit::farm: {
            const auto p = pens(r);
            return {{"sheep", 4, p[0].inset(1), 1, false}, {"pig", 4, p[1].inset(1), 1, false}, {"rabbit", 5, p[2].inset(1), 1, false}, {"cow", 3, p[3].inset(1), 1, false}};
        }
        case Exhibit::cafe: break;
    }
    return {};
}

class Zoo {
public:
    Zoo(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, kName), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), mid_(W_ / 2), plan_(plan_of(p_)) {
        walk_ = {world.mix({{"packed_mud", 5}, {"mud_bricks", 1}, {"rooted_dirt", 1}}), world.mix({{"cobblestone", 2}, {"andesite", 1}}), ""};
        rock_ = world.mix({{"stone", 3}, {"andesite", 3}, {"cobblestone", 1}, {"tuff", 1}, {"mossy_cobblestone", 1}});
        dry_rock_ = world.mix({{"terracotta", 2}, {"orange_terracotta", 2}, {"red_sandstone", 1}, {"smooth_red_sandstone", 1}});
        grass_ = world.mix({{"grass_block[snowy=false]", 7}, {"moss_block", 1}});
    }

    void build() {
        if (p_.climate() == Climate::dry) {  // gardens need better soil than the desert's
            for (int v = kGate; v < D_ - 2; ++v) {
                for (int u = 2; u < W_ - 2; ++u) {
                    p_.put(u, 0, v, grass_);
                    p_.put(u, -1, v, "dirt");
                }
            }
        }
        front();
        for (const Part& part : plan_.parts) {
            place(part);
        }
        // The main walk, a loop with rounded corners, and its way in.
        const Rect2 l = plan_.loop;
        const auto a = [](int value) { return static_cast<double>(value); };
        pave_along(p_, curve(std::vector<P2>{{a(l.u0 + 6), a(l.v0)}, {a(mid_), a(l.v0)}, {a(l.u1 - 6), a(l.v0)}, {a(l.u1), a(l.v0 + 6)}, {a(l.u1), a(l.mid_v())}, {a(l.u1), a(l.v1 - 6)}, {a(l.u1 - 6), a(l.v1)},
                                              {a(mid_), a(l.v1)}, {a(l.u0 + 6), a(l.v1)}, {a(l.u0), a(l.v1 - 6)}, {a(l.u0), a(l.mid_v())}, {a(l.u0), a(l.v0 + 6)}}, true), 2.7, walk_);
        pave_along(p_, {{a(mid_), a(kGate)}, {a(mid_), a(l.v0)}}, 3.6, walk_);
        for (int v = kGate; v <= l.v0; ++v) {
            for (int u = mid_ - 2; u <= mid_ + 2; ++u) {
                p_.put(u, 0, v, walk_.middle);
            }
        }
        for (const P2& door : doors_) {
            const double u = std::clamp(door.u, l.u0 + 0.0, l.u1 + 0.0), v = std::clamp(door.v, l.v0 + 0.0, l.v1 + 0.0);
            const double du0 = std::min(u - l.u0, l.u1 - u), dv0 = std::min(v - l.v0, l.v1 - v);
            const P2 to = du0 < dv0 ? P2{u - l.u0 < l.u1 - u ? l.u0 + 0.0 : l.u1 + 0.0, v} : P2{u, v - l.v0 < l.v1 - v ? l.v0 + 0.0 : l.v1 + 0.0};
            pave_way(p_, door, to, 1.9, walk_);
        }
        dress();
        for (int v = kGate; v <= l.v0; ++v) {  // the view from the gate stays open
            for (int u = mid_ - 6; u <= mid_ + 6; ++u) {
                if (p_.cover(u, v) == Cover::free) {
                    p_.mark(u, v, Cover::lawn);
                }
            }
        }
        plant_rest(p_, 0.62, 0.22, 0.07);
        build_drive(p_, mid_, 3.2, asphalt(p_.world()));
    }

private:
    // ---- Front ----

    void front() {
        const Paving road = asphalt(p_.world()), stone{p_.world().mix({{"smooth_stone", 2}, {"polished_andesite", 1}}), p_.world().mix({{"polished_andesite", 1}}), ""};
        pave(p_, {mid_ - 4, 0, mid_ + 4, 18}, road);
        car_park(p_, {5, 2, mid_ - 5, 18}, 0.65, rng_);
        car_park(p_, {mid_ + 5, 2, W_ - 6, 18}, 0.55, rng_);
        pave(p_, {5, 19, W_ - 6, kGate - 1}, stone);
        // The wall round the zoo: stone below, green above.
        for (int v = kGate; v < D_ - 1; ++v) {
            for (int u = 2; u < W_ - 2; ++u) {
                if (u != 2 && u != W_ - 3 && v != kGate && v != D_ - 2) {
                    continue;
                }
                if (std::abs(u - mid_) < 14 && v == kGate) {
                    continue;
                }
                p_.put(u, 1, v, rock_);
                p_.put(u, 2, v, rock_);
                p_.put(u, 3, v, (u + v) % 5 == 0 ? "stone_brick_slab[type=bottom]" : "oak_leaves[persistent=true]");
                p_.mark(u, v, Cover::built);
            }
        }
        // The gate: two rock towers with a log beam between them, and ticket halls on both sides.
        for (const int side : {-1, 1}) {
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    const int tall = 9 - std::abs(a) - std::abs(b) / 2 - static_cast<int>(2 * unit_at(p_.seed(), a, side, b));
                    for (int h = 1; h <= tall; ++h) {
                        p_.put(mid_ + side * 7 + a, h, kGate + b, rock_);
                    }
                    p_.mark(mid_ + side * 7 + a, kGate + b, Cover::built);
                }
            }
            plant(p_, mid_ + side * 11, kGate + 2, Plant::palm, rng_);
            const Rect2 r = side < 0 ? Rect2{mid_ - 26, kGate - 4, mid_ - 14, kGate + 4} : Rect2{mid_ + 14, kGate - 4, mid_ + 26, kGate + 4};
            build_hall(p_, {.walls = r, .height = 5, .openings = {{Side::front, 6, 1}, {side < 0 ? Side::right : Side::left, 6, 1}}, .bay = 4}, make_skin(p_.world(), "chalet"));
            for (int u = r.u0 + 2; u <= r.u1 - 2; ++u) {
                if (std::abs(u - r.mid_u()) > 1) {
                    p_.put(u, 1, r.v0 + 3, u % 3 == 0 ? p_.facing("barrel", Side::front, "open=false") : std::string("spruce_planks"));
                }
            }
        }
        for (int u = mid_ - 8; u <= mid_ + 8; ++u) {
            p_.put(u, 8, kGate, p_.axis("stripped_jungle_log", true));
            p_.put(u, 9, kGate, u % 2 == 0 ? "jungle_leaves[persistent=true]" : "jungle_slab[type=bottom]");
            if (std::abs(u - mid_) <= 4) {
                p_.put(u, 0, kGate, stone.middle);
                p_.put(u, 1, kGate, std::abs(u - mid_) == 4 || std::abs(u - mid_) == 2 ? "stripped_jungle_log[axis=y]" : "air");
                p_.mark(u, kGate, Cover::path);
            }
            if (std::abs(u - mid_) % 4 == 0 && std::abs(u - mid_) < 6) {
                p_.put(u, 7, kGate, "lantern[hanging=true]");
            }
        }
        // Stone animals greet the visitors.
        elephant(mid_ - 14, kGate + 10);
        giraffe(mid_ + 13, kGate + 10);
    }

    void elephant(int u, int v) {
        const Mix grey = p_.world().mix({{"andesite", 3}, {"stone", 2}, {"light_gray_concrete", 1}});
        const auto n = [](int value) { return static_cast<double>(value); };
        p_.mark(Rect2{u - 6, v - 3, u + 7, v + 3}, Cover::planted);
        for (const int a : {-3, 2}) {
            for (const int b : {-2, 1}) {
                p_.fill(u + a, 1, v + b, u + a + 1, 4, v + b + 1, grey);
            }
        }
        egg(p_, {n(u), 6, v + 0.0}, 5, 2.9, 2.8, grey);
        egg(p_, {n(u + 6), 7.5, n(v)}, 2.4, 2.4, 2.1, grey);
        for (const int b : {-3, 3}) {
            p_.fill(u + 5, 6, v + b, u + 6, 9, v + b, grey);
        }
        for (int h = 2; h <= 6; ++h) {
            p_.put(u + 8 + (h < 4 ? 1 : 0), h, v, grey);
        }
        for (const int b : {-1, 1}) {
            p_.put(u + 8, 5, v + b, "bone_block[axis=x]");
            p_.put(u + 9, 5, v + b, "smooth_quartz_slab[type=bottom]");
            p_.put(u + 8, 8, v + b, "black_concrete");
        }
    }

    void giraffe(int u, int v) {
        const Mix coat = p_.world().mix({{"yellow_terracotta", 3}, {"orange_terracotta", 2}, {"brown_terracotta", 2}});
        p_.mark(Rect2{u - 4, v - 2, u + 5, v + 2}, Cover::planted);
        for (const int a : {-2, 2}) {
            for (const int b : {-1, 1}) {
                p_.fill(u + a, 1, v + b, u + a, 5, v + b, coat);
            }
        }
        egg(p_, {u + 0.0, 7, v + 0.0}, 3.3, 1.7, 1.6, coat);
        beam(p_, {u + 2.0, 8, v + 0.0}, {u + 4.0, 14, v + 0.0}, coat);
        beam(p_, {u + 3.0, 8, v + 0.0}, {u + 5.0, 14, v + 0.0}, coat);
        p_.fill(u + 4, 14, v, u + 6, 15, v, coat);
        p_.put(u + 4, 16, v, "brown_terracotta");
        p_.put(u + 7, 14, v, "white_terracotta");
    }

    // ---- Shared pieces ----

    void place(const Part& part) {
        switch (part.what) {
            case Exhibit::savanna: savanna(part); break;
            case Exhibit::sniffer_wood: sniffer_wood(part); break;
            case Exhibit::bamboo: bamboo(part); break;
            case Exhibit::aviary: aviary(part.r, part.view); break;
            case Exhibit::reptiles: reptiles(part.r, part.view); break;
            case Exhibit::farm: farm(part.r, part.view); break;
            case Exhibit::rainforest: rainforest(part.r, part.view); break;
            case Exhibit::penguins: penguins(part.r, part.view); break;
            case Exhibit::aquarium: aquarium(part.r); break;
            case Exhibit::cafe: cafe(part.r); break;
        }
    }

    // A sunken enclosure: steep rock down to the floor, and a rail along the top. A ladder and a gate are for the keepers.
    void pit(const Rect2& r, const Mix& floor, const Mix& wall) {
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const int in = std::min({u - r.u0, r.u1 - u, v - r.v0, r.v1 - v});
                if (in == 0) {
                    p_.put(u, 0, v, "stone_bricks");
                    p_.put(u, 1, v, "cobblestone_wall");
                } else {
                    // Boulders along the foot of the wall break its straight line, but give no way out.
                    const int h = in == 1 ? 0 : -kPit + (in == 2 && unit_at(p_.seed(), u, 8, v) < 0.3 ? 1 : 0);
                    if (in == 1) {
                        for (int k = -kPit; k <= 0; ++k) {
                            p_.put(u, k, v, wall);
                        }
                        p_.put(u, 0, v, "stone_brick_slab[type=bottom]");
                    } else {
                        p_.set_top(u, v, h, h == -kPit ? floor : wall, wall);
                        if (h != -kPit) {
                            p_.put(u, h, v, wall);
                        }
                    }
                }
                p_.mark(u, v, in < 3 ? Cover::built : Cover::planted);
            }
        }
        const int lu = r.u0 + 2, lv = r.v1 - 3;
        for (int h = 1 - kPit; h <= 0; ++h) {
            p_.put(lu, h, lv, p_.facing("ladder", Side::right, "waterlogged=false"));
        }
        p_.set_top(lu, lv, -kPit, floor, wall);
        for (int h = 1 - kPit; h <= 0; ++h) {
            p_.put(lu, h, lv, p_.facing("ladder", Side::right, "waterlogged=false"));
        }
        p_.put(r.u0 + 1, 0, lv, "stone_bricks");
        p_.put(r.u0, 1, lv, p_.facing("oak_fence_gate", Side::left, "in_wall=true,open=false,powered=false"));
    }

    // A roofed deck from which people look down into an enclosure.
    void deck(int u, int v, Side view) {
        // `out` counts from the rail back towards the walk.
        const auto put = [&](int k, int out, int h, const std::string& what) {
            p_.put(u + (dv(view) != 0 ? k : du(view) * out), h, v + (du(view) != 0 ? k : dv(view) * out), what);
        };
        for (int k = -4; k <= 4; ++k) {
            for (int out = 0; out <= 4; ++out) {
                put(k, out, 1, "spruce_planks");
                p_.mark(u + (dv(view) != 0 ? k : du(view) * out), v + (du(view) != 0 ? k : dv(view) * out), Cover::built);
                if (out == 0 || std::abs(k) == 4) {
                    put(k, out, 2, "spruce_fence");
                }
                const bool post = std::abs(k) == 4 && (out == 0 || out == 4);
                for (int h = 2; post && h <= 5; ++h) {
                    put(k, out, h, "stripped_spruce_log[axis=y]");
                }
                put(k, out, 6, std::abs(k) == 4 || out == 0 || out == 4 ? "spruce_slab[type=bottom]" : "hay_block[axis=y]");
                if (std::abs(k) < 3 && out > 0 && out < 4) {
                    put(k, out, 7, "spruce_slab[type=bottom]");
                }
            }
            if (std::abs(k) <= 1) {
                put(k, 5, 1, p_.stairs("spruce", across(view)));
                p_.mark(u + (dv(view) != 0 ? k : du(view) * 5), v + (du(view) != 0 ? k : dv(view) * 5), Cover::built);
            }
        }
        put(0, 2, 5, "lantern[hanging=true]");
        doors_.push_back({u + du(view) * 6.0, v + dv(view) * 6.0});
    }
    void deck_for(const Part& part) {
        const Rect2 r = part.r;
        const int u = part.view == Side::right ? r.u1 - 2 : part.view == Side::left ? r.u0 + 2 : r.mid_u();
        const int v = part.view == Side::front ? r.v0 + 2 : part.view == Side::back ? r.v1 - 2 : r.mid_v();
        deck(u, v, part.view);
    }

    void boulder(int u, int v, double size, const Mix& what) {
        egg(p_, {u + 0.0, p_.top(u, v) + size * 0.3, v + 0.0}, size, size * 0.8, size * 0.9, what);
    }
    void pond(int cu, int cv, double ru, double rv) {
        const int h = p_.top(cu, cv);
        const std::uint64_t shore = rng_.bits();
        for (int v = static_cast<int>(cv - rv) - 1; v <= cv + rv + 1; ++v) {
            for (int u = static_cast<int>(cu - ru) - 1; u <= cu + ru + 1; ++u) {
                const double d = std::hypot((u - cu) / ru, (v - cv) / rv) + 0.5 * (noise2(shore, u / 3.0, v / 3.0) - 0.5);
                if (d < 1 && p_.top(u, v) == h) {
                    p_.put(u, h, v, "water[level=0]");
                    p_.put(u, h - 1, v, d < 0.6 ? "water[level=0]" : "clay");
                    p_.put(u, h - 2, v, "clay");
                    p_.mark(u, v, Cover::water);
                }
            }
        }
    }

    // ---- Exhibits ----

    void savanna(const Part& part) {
        const Rect2 r = part.r;
        const Mix ground = p_.world().mix({{"coarse_dirt", 2}, {"packed_mud", 2}, {"smooth_sandstone", 1}, {"rooted_dirt", 1}});
        pit(r, ground, dry_rock_);
        pond(r.u0 + r.width() / 4, r.mid_v() + 3, 5, 3.5);
        for (int i = 0; i < r.width() / 11 + 1; ++i) {
            const int u = r.u0 + 7 + i * 11, v = r.mid_v() + (i % 2 == 0 ? -3 : 5);
            if (p_.cover(u, v) == Cover::planted) {
                plant(p_, u, v, Plant::acacia, rng_);
            }
        }
        boulder(r.u1 - 9, r.v1 - 7, 3.4, dry_rock_);
        boulder(r.u1 - 13, r.v1 - 6, 2.4, dry_rock_);
        for (int v = r.v0 + 3; v <= r.v1 - 3; ++v) {
            for (int u = r.u0 + 3; u <= r.u1 - 3; ++u) {
                const int h = p_.top(u, v);
                if (h == -kPit && p_.get(u, h + 1, v) == air && p_.cover(u, v) == Cover::planted && noise2(p_.seed(), u / 5.0, v / 5.0) > 0.5) {
                    p_.put(u, h, v, "grass_block[snowy=false]");
                    if (unit_at(p_.seed(), u, 3, v) < 0.5) {
                        p_.put(u, h + 1, v, unit_at(p_.seed(), u, 4, v) < 0.5 ? "short_dry_grass" : "short_grass");
                    }
                }
            }
        }
        shelter(r.mid_u() + 2, r.v1 - 7);
        deck_for(part);
    }

    // Straw under a roof, where the animals sleep.
    void shelter(int u, int v) {
        const int g = p_.top(u, v);
        for (int b = 0; b <= 4; ++b) {
            for (int a = -3; a <= 3; ++a) {
                p_.put(u + a, g, v + b, "packed_mud");
                p_.put(u + a, g + 5, v + b, "spruce_slab[type=bottom]");
                if (b == 4) {
                    p_.fill(u + a, g + 1, v + b, u + a, g + 4, v + b, "spruce_planks");
                } else if (b == 0 && std::abs(a) == 3) {
                    p_.fill(u + a, g + 1, v + b, u + a, g + 4, v + b, "stripped_spruce_log[axis=y]");
                } else {
                    p_.put(u + a, g + 1, v + b, b == 3 && a % 2 != 0 ? "hay_block[axis=y]" : "air");
                }
            }
        }
    }

    void sniffer_wood(const Part& part) {
        const Rect2 r = part.r;
        pit(r, p_.world().mix({{"moss_block", 2}, {"grass_block[snowy=false]", 3}, {"podzol[snowy=false]", 2}}), rock_);
        pond(r.u1 - 9, r.v1 - 9, 5, 4);
        for (int i = 0; i < 9; ++i) {
            const int u = rng_.pick(r.u0 + 7, r.u1 - 7), v = rng_.pick(r.v0 + 9, r.v1 - 6);
            if (p_.cover(u, v) == Cover::planted && p_.get(u, p_.top(u, v) + 1, v) == air) {
                plant(p_, u, v, rng_.chance(0.5) ? Plant::oak : rng_.chance(0.5) ? Plant::spruce : Plant::birch, rng_);
            }
        }
        for (int v = r.v0 + 3; v <= r.v1 - 3; ++v) {
            for (int u = r.u0 + 3; u <= r.u1 - 3; ++u) {
                if (p_.cover(u, v) == Cover::planted && p_.get(u, 1 - kPit, v) == air && p_.get(u, -kPit, v) != air) {
                    const double roll = unit_at(p_.seed(), u, 5, v);
                    p_.put(u, 1 - kPit, v, roll < 0.2 ? "fern" : roll < 0.34 ? "short_grass" : roll < 0.37 ? "torchflower" : roll < 0.4 ? "brown_mushroom" : "air");
                }
            }
        }
        // A hollow trunk to sleep in.
        const int lu = r.u0 + 8, lv = r.v1 - 7;
        for (int a = 0; a <= 6; ++a) {
            for (int b = -2; b <= 2; ++b) {
                for (int h = 0; h <= 3; ++h) {
                    if (std::abs(std::hypot(b, h - 1.4) - 2) < 0.75) {
                        p_.put(lu + a, 1 - kPit + h, lv + b, p_.axis("dark_oak_log", true));
                    } else if (std::hypot(b, h - 1.4) < 1.3) {
                        p_.put(lu + a, 1 - kPit + h, lv + b, air);
                    }
                }
            }
        }
        deck_for(part);
    }

    void bamboo(const Part& part) {
        const Rect2 r = part.r;
        pit(r, p_.world().mix({{"grass_block[snowy=false]", 3}, {"moss_block", 2}, {"podzol[snowy=false]", 1}}), rock_);
        pond(r.mid_u(), r.mid_v() + 1, 5, 3.2);
        for (int v = r.v0 + 3; v <= r.v1 - 3; ++v) {
            for (int u = r.u0 + 3; u <= r.u1 - 3; ++u) {
                const int g = p_.top(u, v);
                if (g == -kPit && p_.cover(u, v) == Cover::planted && noise2(p_.seed() ^ 5, u / 4.0, v / 4.0) > 0.58 && unit_at(p_.seed(), u, 6, v) < 0.6) {
                    const int tall = 4 + static_cast<int>(5 * unit_at(p_.seed(), u, 7, v));
                    for (int h = 1; h <= tall; ++h) {
                        // Stage 1 bamboo has finished growing.
                        p_.put(u, g + h, v, h == tall ? "bamboo[age=0,leaves=large,stage=1]" : h >= tall - 2 ? "bamboo[age=0,leaves=small,stage=1]" : "bamboo[age=0,leaves=none,stage=1]");
                    }
                }
            }
        }
        boulder(r.u0 + 6, r.v1 - 6, 2.8, rock_);
        // A red shrine-like shelter.
        const int cu = r.u1 - 6, cv = r.v1 - 6, g = -kPit;
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                p_.fill(cu + a, g + 1, cv + b, cu + a, g + 8, cv + b, Mix(air));
                p_.put(cu + a, g, cv + b, "polished_andesite");
                if (std::abs(a) == 2 && std::abs(b) == 2) {
                    p_.fill(cu + a, g + 1, cv + b, cu + a, g + 3, cv + b, "stripped_mangrove_log[axis=y]");
                }
            }
        }
        for (int layer = 0; layer < 3; ++layer) {
            for (int b = -3 + layer; b <= 3 - layer; ++b) {
                for (int a = -3 + layer; a <= 3 - layer; ++a) {
                    const int half = 3 - layer;
                    const bool edge = std::abs(a) == half || std::abs(b) == half;
                    const Side in = std::abs(a) == half ? (a > 0 ? Side::left : Side::right) : (b > 0 ? Side::front : Side::back);
                    p_.put(cu + a, g + 4 + layer, cv + b, edge ? p_.stairs("dark_prismarine", in) : std::string("dark_prismarine"));
                }
            }
        }
        deck_for(part);
    }

    // A net over trees and a stream, held up by curved ribs.
    void aviary(const Rect2& r, Side view) {
        const double cu = (r.u0 + r.u1) / 2.0, cv = (r.v0 + r.v1) / 2.0, ru = r.width() / 2.0 - 1, rv = r.depth() / 2.0 - 1, tall = 15;
        const BlockId net = p_.id("iron_bars"), rib = p_.id("waxed_weathered_copper"), base = p_.id("stone_bricks");
        const auto inside = [&](int u, int h, int v) { return std::pow(std::abs((u - cu) / ru), 2.4) + std::pow(std::abs((v - cv) / rv), 2.4) + std::pow(h / tall, 2.2) < 1; };
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                for (int h = 0; h <= tall + 1; ++h) {
                    if (!inside(u, h, v)) {
                        continue;
                    }
                    bool shell = false;
                    for (const auto& [a, b, k] : {std::tuple{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}}) {
                        shell |= !inside(u + a, h + k, v + b);
                    }
                    if (h == 0) {
                        p_.mark(u, v, shell ? Cover::built : Cover::free);
                        p_.put(u, 0, v, shell ? Mix(base) : grass_);
                    } else if (shell) {
                        const bool ribbed = std::abs(v - static_cast<int>(cv)) % 6 == 0 || (h == 1) || (u == static_cast<int>(cu) && h > 3);
                        p_.put(u, h, v, h == 1 ? base : ribbed ? rib : net);
                    }
                }
            }
        }
        // A lobby with two gates, so that no bird slips out.
        const int du0 = du(view), mv = r.mid_v();
        const int edge = du0 > 0 ? r.u1 : r.u0;
        for (int k = -3; k <= 2; ++k) {
            for (int b = -2; b <= 2; ++b) {
                const int u = edge + du0 * k, v = mv + b;
                p_.mark(u, v, std::abs(b) == 2 ? Cover::built : Cover::path);
                p_.put(u, 0, v, walk_.middle);
                for (int h = 1; h <= 4; ++h) {
                    const bool wall = std::abs(b) == 2 || h == 4 || ((k == -3 || k == 2) && b != 0) || ((k == -3 || k == 2) && h == 3);
                    p_.put(u, h, v, wall ? Mix(p_.id(h == 4 ? "spruce_slab[type=bottom]" : h == 1 ? "stone_bricks" : "stripped_spruce_wood[axis=y]")) : Mix(air));
                }
            }
        }
        for (const int k : {-3, 2}) {
            p_.door(edge + du0 * k, 1, mv, across(view), "spruce");
        }
        doors_.push_back({edge + du0 * 4.0, mv + 0.0});
        // A round walk, a stream with a bridge, trees and perches.
        const double turn = ru - 5;
        std::vector<P2> way{{edge - du0 * 4.0, mv + 0.0}};
        for (int i = 0; i <= 10; ++i) {
            const double angle = (du0 > 0 ? 0 : 3.1416) + i * 0.6283;
            way.push_back({cu + std::cos(angle) * turn, cv + std::sin(angle) * (rv - 6)});
        }
        pave_along(p_, curve(way), 1.6, walk_);
        pond(static_cast<int>(cu), static_cast<int>(cv), 3.6, 4.5);
        for (int i = 0; i < 26; ++i) {
            const int u = rng_.pick(r.u0 + 4, r.u1 - 4), v = rng_.pick(r.v0 + 5, r.v1 - 5);
            if (p_.all_free({u, v, u, v}) && inside(u, 9, v)) {
                if (i % 3 != 0) {
                    p_.put(u, 1, v, "jungle_leaves[persistent=true]");
                    p_.mark(u, v, Cover::planted);
                } else {
                    for (int h = 1; h <= 5; ++h) {
                        p_.put(u, h, v, "jungle_log[axis=y]");
                    }
                    for (int b = -2; b <= 2; ++b) {
                        for (int a = -2; a <= 2; ++a) {
                            for (int h = 5; h <= 7; ++h) {
                                if (std::hypot(a, b, (h - 5.6) * 1.4) < 2.4 && inside(u + a, h + 1, v + b)) {
                                    p_.put_if_air(u + a, h, v + b, "jungle_leaves[persistent=true]");
                                }
                            }
                        }
                    }
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
    }

    // Glass cases along both walls, and a beach for turtles behind.
    void reptiles(const Rect2& r, Side view) {
        const Rect2 h{r.u0 + 1, r.v0 + 1, r.u1 - 1, r.v1 - 13};
        const int door_v = h.mid_v();
        build_hall(p_, {.walls = h, .height = 6, .cap = Cap::hip, .openings = {{view, h.depth() / 2, 2}}, .windows = true}, make_skin(p_.world(), "sandstone"));
        const auto box = [&](int u0, int v0, int u1, int v1, Side glass, int kind) {
            const std::array<std::string_view, 4> floors{"sand", "moss_block", "red_sand", "mud"};
            for (int v = v0; v <= v1; ++v) {
                for (int u = u0; u <= u1; ++u) {
                    const bool pane = (glass == Side::back && v == v1) || (glass == Side::front && v == v0);
                    const bool side = u == u0 || u == u1;
                    p_.put(u, 1, v, floors[static_cast<std::size_t>(kind)]);
                    for (int k = 2; k <= 4; ++k) {
                        p_.put(u, k, v, k == 4 ? Mix(p_.id("dark_oak_planks")) : side ? Mix(p_.id("dark_oak_planks")) : pane ? Mix(p_.id("glass")) : Mix(air));
                    }
                    if (!side && !pane && unit_at(p_.seed(), u, 9, v) < 0.4) {
                        p_.put(u, 2, v, kind == 0 ? "dead_bush" : kind == 1 ? "fern" : kind == 2 ? "short_dry_grass" : "brown_mushroom");
                    }
                }
            }
            p_.put((u0 + u1) / 2, 4, (v0 + v1) / 2, "shroomlight");
        };
        int kind = 0;
        for (int u = h.u0 + 1; u + 5 < h.u1; u += 6) {
            box(u, h.v0 + 1, u + 5, h.v0 + 3, Side::back, kind++ % 4);
            box(u, h.v1 - 3, u + 5, h.v1 - 1, Side::front, kind++ % 4);
        }
        doors_.push_back({view == Side::right ? h.u1 + 2.0 : h.u0 - 2.0, door_v + 0.0});
        const Rect2 beach{r.u0, r.v1 - 12, r.u1, r.v1};
        pit(beach, Mix(p_.id("sand")), rock_);
        for (int v = beach.v0 + 2; v <= beach.v1 - 2; ++v) {  // the sand rests on stone
            for (int u = beach.u0 + 2; u <= beach.u1 - 2; ++u) {
                p_.put(u, -kPit - 1, v, "sandstone");
            }
        }
        pond(beach.mid_u() + 2, beach.mid_v() + 1, 7, 2.6);
        boulder(beach.u0 + 5, beach.mid_v(), 1.9, rock_);
        for (int u = beach.u0 + 6; u < beach.u1; u += 12) {
            plant(p_, u, beach.v0 + 4, Plant::palm, rng_);
        }
    }

    void farm(const Rect2& r, Side view) {
        const Rect2 barn{r.u0 + 2, r.v0 + 1, r.u1 - 2, r.v0 + 10};
        const int door = view == Side::front ? barn.width() / 2 : barn.depth() / 2 - 1;
        build_hall(p_, {.walls = barn, .height = 6, .steep = false, .openings = {{view, door, 3}, {Side::back, barn.width() / 2 - 1, 3}}}, make_skin(p_.world(), "barn"));
        for (int u = barn.u0 + 1; u < barn.u1; ++u) {
            if (u % 3 != 0) {
                p_.put(u, 1, barn.v0 + 1, "hay_block[axis=y]");
                if (u % 2 == 0) {
                    p_.put(u, 2, barn.v0 + 1, "hay_block[axis=y]");
                }
            }
        }
        doors_.push_back({view == Side::right ? barn.u1 + 2.0 : barn.u0 - 2.0, barn.v0 + barn.depth() / 2.0});
        const auto all = pens(r);
        pave(p_, {r.mid_u() - 1, barn.v1 + 1, r.mid_u() + 1, r.v1 - 1}, walk_);
        for (int v = barn.v1 + 1; v < r.v1; ++v) {
            p_.put(r.mid_u(), 0, v, walk_.middle);
        }
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Rect2 pen = all[i];
            p_.fill(pen.u0, 0, pen.v0, pen.u1, 0, pen.v1, i == 1 ? p_.world().mix({{"mud", 2}, {"coarse_dirt", 2}, {"packed_mud", 1}}) : grass_);
            p_.mark(pen, i == 1 ? Cover::planted : Cover::lawn);
            fence_round(p_, pen, "oak_fence");
            const int gu = pen.u0 > r.mid_u() ? pen.u0 : pen.u1, gv = pen.mid_v();
            p_.put(gu, 1, gv, p_.facing("oak_fence_gate", Side::left, "in_wall=false,open=false,powered=false"));
            // Nothing to climb stands next to the fence.
            const int out = pen.u0 > r.mid_u() ? pen.u1 - 3 : pen.u0 + 3;
            p_.put(out, 1, pen.v0 + 3, "water_cauldron[level=3]");
            p_.put(out, 1, pen.v1 - 3, "hay_block[axis=y]");
            p_.mark(out, pen.v0 + 3, Cover::built);
            p_.mark(out, pen.v1 - 3, Cover::built);
        }
    }

    // A long glass vault with a wood inside, a waterfall and a walk that winds through.
    void rainforest(const Rect2& r, Side view) {
        const double half = r.width() / 2.0, tall = 15;
        const BlockId glass = p_.id("glass"), rib = p_.id("white_concrete"), base = p_.id("stone_bricks");
        const auto roof = [&](int u) { return tall * std::pow(std::max(0.0, 1 - std::pow(std::abs(u - (r.u0 + r.u1) / 2.0) / half, 2.5)), 0.45); };
        const Mix floor = p_.world().mix({{"moss_block", 2}, {"podzol[snowy=false]", 2}, {"grass_block[snowy=false]", 2}, {"rooted_dirt", 1}});
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const int top = static_cast<int>(roof(u)), next = std::min(static_cast<int>(roof(u - 1)), static_cast<int>(roof(u + 1)));
                const bool end = v == r.v0 || v == r.v1, frame = (v - r.v0) % 6 == 0 || end;
                p_.put(u, 0, v, floor);
                for (int h = 1; h <= top; ++h) {
                    const bool shell = h == top || h > next || u == r.u0 || u == r.u1;
                    if (shell || end) {
                        const bool bar = shell ? (frame || u == r.mid_u()) : (u - r.mid_u()) % 5 == 0 || h % 6 == 0;
                        p_.put(u, h, v, h <= 2 && (u == r.u0 || u == r.u1 || end) ? base : bar ? rib : glass);
                    } else {
                        p_.put(u, h, v, air);
                    }
                }
                p_.mark(u, v, end || u <= r.u0 + 1 || u >= r.u1 - 1 ? Cover::built : Cover::free);
            }
        }
        // Doors with a lobby at the visitors' side.
        const int edge = view == Side::right ? r.u1 : r.u0, s = du(view), mv = r.v0 + 9;
        for (int k = -3; k <= 1; ++k) {
            for (int b = -2; b <= 2; ++b) {
                p_.put(edge + s * k, 0, mv + b, walk_.middle);
                p_.mark(edge + s * k, mv + b, std::abs(b) == 2 ? Cover::built : Cover::path);
                for (int h = 1; h <= 4; ++h) {
                    const bool wall = std::abs(b) == 2 || h == 4 || ((k == -3 || k == 1) && (b != 0 || h == 3));
                    p_.put(edge + s * k, h, mv + b, wall ? (h == 4 ? rib : h == 1 ? base : glass) : air);
                }
            }
        }
        for (const int k : {-3, 1}) {
            p_.door(edge + s * k, 1, mv, across(view), "warped");
        }
        doors_.push_back({edge + s * 3.0, mv + 0.0});
        // The waterfall: rock against the far end, with water in a slot, so it stays as it is.
        const int fu = r.mid_u(), fv = r.v1 - 4;
        for (int b = -3; b <= 2; ++b) {
            for (int a = -5; a <= 5; ++a) {
                const int high = static_cast<int>(9 - std::abs(a) * 0.9 + b * 1.2 - 2 * noise2(p_.seed(), a + 20.5, b / 2.0));
                for (int h = 1; h <= std::min(high, static_cast<int>(roof(fu + a)) - 2); ++h) {
                    p_.put(fu + a, h, fv + b, rock_);
                }
                p_.mark(fu + a, fv + b, Cover::built);
            }
        }
        for (int h = 1; h <= 7; ++h) {
            p_.put(fu, h, fv - 4, h == 7 ? "water[level=0]" : "water[level=8]");
            for (const int a : {-1, 1}) {
                p_.put(fu + a, h, fv - 4, rock_);
            }
            p_.put(fu, h, fv - 5, "light_blue_stained_glass");
            p_.put(fu, h, fv - 3, rock_);
        }
        p_.put(fu, 8, fv - 4, "mossy_cobblestone");
        const int pool_v = r.v1 - 14;
        pond(fu, pool_v, 5, 3);
        std::vector<P2> way{{edge - s * 4.0, mv + 0.0}, {fu + 0.0, mv - 3.0}, {edge - s * (r.width() - 6.0), mv + 1.0}, {edge - s * (r.width() - 6.0), r.mid_v() + 2.0}, {edge - s * (r.width() - 7.0), r.v1 - 11.0}};
        pave_along(p_, curve(way), 1.6, walk_);
        way = {{edge - s * 5.0, mv + 0.0}, {edge - s * 6.0, r.mid_v() + 1.0}, {edge - s * 6.0, r.v1 - 10.0}};
        pave_along(p_, curve(way), 1.6, walk_);
        for (int i = 0; i < 60; ++i) {
            const int u = rng_.pick(r.u0 + 3, r.u1 - 3), v = rng_.pick(r.v0 + 3, r.v1 - 5);
            if (!p_.all_free({u, v, u, v})) {
                continue;
            }
            p_.mark(u, v, Cover::planted);
            if (i % 4 == 0) {
                const int high = std::min(9, static_cast<int>(roof(u)) - 4);
                for (int h = 1; h <= high; ++h) {
                    p_.put(u, h, v, "jungle_log[axis=y]");
                }
                for (int b = -3; b <= 3; ++b) {
                    for (int a = -3; a <= 3; ++a) {
                        for (int h = high - 1; h <= high + 2; ++h) {
                            if (std::hypot(a, b, (h - high) * 1.7) < 3.2 && h < roof(u + a) - 1 && v + b > r.v0 && v + b < r.v1) {
                                p_.put_if_air(u + a, h, v + b, "jungle_leaves[persistent=true]");
                            }
                        }
                    }
                }
            } else {
                static constexpr std::array kUnder{"fern", "jungle_leaves[persistent=true]", "blue_orchid", "flowering_azalea", "short_grass", "melon"};
                p_.put(u, 1, v, kUnder[static_cast<std::size_t>(rng_.pick(0, 5))]);
            }
        }
        for (int v = r.v0 + 5; v < r.v1 - 6; v += 6) {
            p_.put(r.mid_u(), static_cast<int>(roof(r.mid_u())) - 1, v + 1, "lantern[hanging=true]");
        }
    }

    // Deep blue water with floes, a rock with a slide, and people watching from a deck. The bears live behind.
    void penguins(const Rect2& r, Side view) {
        const Rect2 pool = pool_of(r);
        const Mix ice = p_.world().mix({{"packed_ice", 2}, {"snow_block", 3}, {"white_concrete", 1}});
        const Mix white = p_.world().mix({{"calcite", 2}, {"white_concrete", 2}, {"light_gray_concrete", 1}});
        pave(p_, {r.u0, r.v0, r.u1, r.v1 - 8}, {Mix(p_.id("smooth_stone")), Mix(p_.id("polished_andesite")), ""});
        dig_water(p_, pool, 4, Mix(p_.id("light_blue_concrete")), [&](int u, int v) {
            const int a = std::min(u - pool.u0, pool.u1 - u), b = std::min(v - pool.v0, pool.v1 - v);
            return a + b > 1;
        });
        for (int v = pool.v0 - 1; v <= pool.v1 + 1; ++v) {
            for (int u = pool.u0 - 1; u <= pool.u1 + 1; ++u) {
                if (p_.cover(u, v) != Cover::water && pool.contains(std::clamp(u, pool.u0, pool.u1), v)) {
                    p_.put(u, 0, v, "white_concrete");
                }
                if (v == pool.v0 - 1 || u == pool.u0 - 1 || u == pool.u1 + 1) {
                    p_.put(u, 0, v, "white_concrete");
                    p_.put(u, 1, v, "glass");
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        for (int i = 0; i < 4; ++i) {  // floes
            const int u = pool.u0 + 4 + i * (pool.width() - 7) / 3, v = pool.v0 + 3 + (i * 5) % std::max(1, pool.depth() - 5);
            for (int b = -1; b <= 1; ++b) {
                for (int a = -2; a <= 1; ++a) {
                    if (std::abs(a) + std::abs(b) < 3 && p_.cover(u + a, v + b) == Cover::water) {
                        p_.put(u + a, 0, v + b, "packed_ice");
                    }
                }
            }
            penguin(u, 1, v);
        }
        // The rock between penguins and bears.
        for (int v = pool.v1; v <= pool.v1 + 2; ++v) {
            for (int u = r.u0 + 1; u <= r.u1 - 1; ++u) {
                const int high = 2 + static_cast<int>(6 * noise2(p_.seed() ^ 3, u / 4.0, v / 3.0));
                for (int h = 0; h <= high; ++h) {
                    p_.put(u, h, v, h == high ? ice : white);
                }
                p_.mark(u, v, Cover::built);
            }
        }
        for (int i = 0; i < 3; ++i) {
            penguin(pool.u0 + 2 + i * 5, 1, pool.v0);
        }
        const Rect2 den{r.u0, r.v1 - 7, r.u1, r.v1};
        pit(den, Mix(p_.id("snow_block")), white);
        // Benches rise in two rows in front of the glass.
        for (int k = 0; k < 2; ++k) {
            for (int u = r.u0 + 4; u <= r.u1 - 4; ++u) {
                if (std::abs(u - r.mid_u()) > 1) {
                    p_.put(u, 1, r.v0 + 2 - 2 * k, k == 0 ? p_.stairs("spruce", Side::front) : std::string("spruce_planks"));
                    if (k == 1) {
                        p_.put(u, 2, r.v0, p_.stairs("spruce", Side::front));
                    }
                }
            }
        }
        doors_.push_back(view == Side::front ? P2{r.mid_u() + 0.0, r.v0 - 1.0} : view == Side::right ? P2{r.u1 + 1.0, r.v0 + 1.0} : P2{r.u0 - 1.0, r.v0 + 1.0});
    }

    // Two blocks tall, black and white: there is no such animal in the game, so these stand still.
    void penguin(int u, int h, int v) {
        if (p_.get(u, h - 1, v) == air) {
            return;
        }
        p_.put(u, h, v, "white_wool");
        p_.put(u, h + 1, v, "black_wool_slab[type=bottom]");
    }

    // A dark hall round a great tank, with a glass tunnel through the water.
    void aquarium(const Rect2& r) {
        const int H = 10;
        Skin skin = make_skin(p_.world(), "modern");
        skin.wall = p_.world().mix({{"blue_concrete", 3}, {"cyan_concrete", 1}, {"light_blue_concrete", 1}});
        skin.floor = "polished_deepslate";
        const Rect2 w = r.inset(1);
        build_hall(p_, {.walls = w, .height = H, .cap = Cap::flat, .openings = {{Side::front, w.width() / 2 - 1, 3}, {Side::back, w.width() / 2 - 1, 3}}, .bay = 6, .windows = false, .ceiling_lights = false}, skin);
        // Waves along the roof's edge, and a leaping dolphin over the door.
        for (int u = w.u0 - 1; u <= w.u1 + 1; ++u) {
            const int wave = static_cast<int>(std::lround(1.5 + 1.5 * std::sin((u - w.u0) * 0.7)));
            for (int h = H + 2; h <= H + 2 + wave; ++h) {
                p_.put(u, h, w.v0, h == H + 2 + wave ? "white_concrete" : "light_blue_concrete");
                p_.put(u, h, w.v1, h == H + 2 + wave ? "white_concrete" : "light_blue_concrete");
            }
        }
        const Rect2 t = tank_of(r);
        const int mid = r.mid_u();
        // A glass vault lets daylight fall into the tank.
        const double reach = t.width() / 2.0 - 1;
        for (int v = t.v0 + 1; v < t.v1; ++v) {
            for (int u = t.u0 + 1; u < t.u1; ++u) {
                const auto high = [&](int at) { return static_cast<int>(std::lround(5.5 * std::sqrt(std::max(0.0, 1 - std::pow((at - mid) / reach, 2))))); };
                const int top = high(u), next = std::min(high(u - 1), high(u + 1));
                const bool end = v == t.v0 + 1 || v == t.v1 - 1, rib = (v - t.v0 - 1) % 4 == 0 || end;
                for (int h = 0; h <= top; ++h) {
                    const bool shell = h == top || h > next;
                    p_.put(u, H + 1 + h, v, shell ? (rib ? "white_concrete" : "light_blue_stained_glass") : end ? "light_blue_stained_glass" : "air");
                }
            }
        }
        const BlockId glass = p_.id("light_blue_stained_glass"), water = p_.id("water[level=0]");
        const std::array coral{"tube_coral_block", "brain_coral_block", "bubble_coral_block", "fire_coral_block", "horn_coral_block"};
        const std::array fan{"tube_coral_fan[waterlogged=true]", "brain_coral_fan[waterlogged=true]", "fire_coral_fan[waterlogged=true]", "horn_coral_fan[waterlogged=true]", "seagrass", "sea_pickle[pickles=3,waterlogged=true]"};
        for (int v = t.v0; v <= t.v1; ++v) {
            for (int u = t.u0; u <= t.u1; ++u) {
                const bool wall = u == t.u0 || u == t.u1 || v == t.v0 || v == t.v1;
                const int a = std::abs(u - mid);
                for (int h = 1; h <= 8; ++h) {
                    const bool tunnel = a <= 1 && h <= 3, lining = (a == 2 && h <= 3) || (a <= 2 && h == 4);
                    p_.put(u, h, v, tunnel ? air : wall || lining ? glass : h <= 7 ? water : air);
                }
                if (wall || a <= 2) {
                    continue;
                }
                p_.put(u, 0, v, "sandstone");
                p_.put(u, 1, v, "sand");
                const double reef = noise2(p_.seed() ^ 9, u / 3.0, v / 3.0), roll = unit_at(p_.seed(), u, 2, v);
                int h = 2;
                if (reef > 0.55) {
                    const int high = 2 + static_cast<int>((reef - 0.55) * 9);
                    for (; h <= high; ++h) {
                        p_.put(u, h, v, coral[static_cast<std::size_t>(noise2(p_.seed() ^ 11, u / 2.5, v / 2.5) * 5) % 5]);
                    }
                }
                if (roll < 0.4) {
                    p_.put(u, h, v, fan[static_cast<std::size_t>(roll * 1000) % fan.size()]);
                } else if (roll > 0.93 && h == 2) {
                    for (; h <= 5; ++h) {
                        p_.put(u, h, v, h == 5 ? "kelp[age=25]" : "kelp_plant");
                    }
                }
            }
        }
        for (int v = t.v0 + 3; v < t.v1; v += 5) {  // lamps over the water, and under the walls of the tunnel
            for (const int u : {t.u0 + 4, t.u1 - 4}) {
                p_.put(u, H, v, "sea_lantern");
            }
            p_.put(mid - 1, 0, v, "sea_lantern");
        }
        for (int v = w.v0 + 1; v < w.v1; ++v) {
            for (const int u : {w.u0 + 1, w.u1 - 1}) {
                if (v % 5 == 0) {
                    p_.put(u, 1, v, "polished_deepslate");
                    p_.put(u, 2, v, "sea_lantern");
                }
            }
        }
        for (const int u : {t.u0 - 2, t.u1 + 2}) {
            for (int v = t.v0 + 3; v < t.v1; v += 6) {
                bench(p_, u, v, u < mid ? Side::right : Side::left, "warped");
            }
        }
        doors_.push_back({mid + 0.0, w.v0 - 2.0});
        doors_.push_back({mid + 0.0, w.v1 + 2.0});
    }

    void cafe(const Rect2& r) {
        const Rect2 h{r.mid_u() - 9, r.v0 + 3, r.mid_u() + 9, r.v0 + 13};
        build_hall(p_, {.walls = h, .height = 5, .openings = {{Side::front, 8, 2}, {Side::back, 8, 2}}}, make_skin(p_.world(), "white"));
        for (int u = h.u0 + 2; u < h.u0 + 7; ++u) {
            p_.put(u, 1, h.v1 - 3, "birch_planks");
            p_.put(u, 1, h.v1 - 1, u % 2 == 0 ? p_.facing("smoker", Side::front, "lit=false") : p_.facing("barrel", Side::front, "open=false"));
        }
        for (int u = h.u1 - 7; u < h.u1 - 1; u += 3) {
            picnic_table(p_, u, h.v0 + 3, false, "birch");
        }
        doors_.push_back({h.mid_u() + 0.0, h.v0 - 2.0});
        const int v0 = h.v1 + 3;
        pave(p_, {r.u0 + 1, v0, r.u1 - 1, std::min(v0 + 11, r.v1)}, {p_.world().mix({{"smooth_sandstone", 2}, {"cut_sandstone", 1}}), Mix(p_.id("polished_andesite")), ""});
        for (int u = h.u0 + 8; u <= h.u0 + 10; ++u) {
            for (int v = h.v1 + 1; v < v0; ++v) {
                p_.put(u, 0, v, walk_.middle);
                p_.mark(u, v, Cover::path);
            }
        }
        for (int u = r.u0 + 5; u < r.u1 - 3; u += 6) {
            parasol(p_, u, v0 + 3, u % 4 == 1 ? "lime" : "yellow");
            parasol(p_, u + 1, v0 + 8, u % 4 == 1 ? "orange" : "lime");
        }
        if (r.v1 - v0 > 26) {
            playground(p_, {r.mid_u() - 8, v0 + 15, r.mid_u() + 7, v0 + 26}, rng_);
        }
    }

    // Lamps, seats, stalls and beds along the walks.
    void dress() {
        static constexpr std::array kStripes{"lime", "orange", "yellow", "light_blue"};
        const Rect2 l = plan_.loop;
        for (int i = 0; i < 4; ++i) {
            const P2 wish{i < 2 ? l.u0 + 9.0 : l.u1 - 9.0, i % 2 == 0 ? l.v0 + 4.0 : l.v1 - 4.0};
            if (const auto spot = free_spot(p_, 5, 5, wish, 1, 16)) {
                const Side faces = spot->mid_v() < l.mid_v() ? Side::front : Side::back;
                kiosk(p_, spot->mid_u(), spot->mid_v(), faces, kStripes[static_cast<std::size_t>(i)], "white", rng_);
            }
        }
        for (int v = kGate + 3; v < D_ - 4; v += 2) {
            for (int u = 5; u < W_ - 5; u += 2) {
                if (p_.cover(u, v) != Cover::free) {
                    continue;
                }
                for (const Side side : all_sides) {
                    if (p_.cover(u + du(side), v + dv(side)) == Cover::path) {
                        const double roll = unit_at(p_.seed(), u, 41, v);
                        if (roll < 0.08) {
                            lamp(p_, u, v, "spruce_fence", 3);
                        } else if (roll < 0.14 && dv(side) != 0 && p_.all_free({u - 1, v, u + 1, v})) {
                            bench(p_, u, v, side, "spruce");
                        } else if (roll < 0.17) {
                            bin(p_, u, v);
                        } else if (roll < 0.21 && p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                            flower_bed(p_, {u - 1, v - 1, u + 1, v + 1}, rng_);
                        }
                        break;
                    }
                }
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_, mid_;
    Plan plan_;
    Paving walk_;
    Mix rock_, dry_rock_, grass_;
    std::vector<P2> doors_;
};

}  // namespace

std::vector<Enclosure> zoo_enclosures(const Site& zoo) {
    const Placing at(zoo, kName);
    std::vector<Enclosure> all;
    for (const Part& part : plan_of(at).parts) {
        for (const Home& home : homes_of(part)) {
            const int xa = at.x(home.r.u0, home.r.v0), xb = at.x(home.r.u1, home.r.v1), za = at.z(home.r.u0, home.r.v0), zb = at.z(home.r.u1, home.r.v1);
            all.push_back({home.animal, home.count, std::min(xa, xb), std::min(za, zb), std::max(xa, xb), std::max(za, zb), at.y(home.feet), home.wet});
        }
    }
    return all;
}

void build_zoo(World& world, const Atlas& atlas, const Site& site) { Zoo(world, atlas, site).build(); }
