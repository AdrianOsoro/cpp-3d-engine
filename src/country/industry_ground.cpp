// What comes out of the ground: a terraced quarry, and the works that refine oil.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/industry_kit.hpp"

namespace industry {

namespace {

constexpr double kPi = std::numbers::pi;

constexpr int kStepDown = 6;    // from one terrace to the next
constexpr double kTerrace = 5.4; // how wide each is

struct Pit {
    double u, v, ru, rv;  // the middle and half the size at the rim
    int terraces;
    double start;         // where the way down begins, from 0 to 1 round the pit
    std::uint64_t seed;

    // Blocks inwards from the rim, negative outside.
    double inside(double a, double b) const {
        const double x = (a - u) / ru, z = (b - v) / rv;
        const double round = std::pow(std::pow(std::abs(x), 3.0) + std::pow(std::abs(z), 3.0), 1 / 3.0);
        const double rough = 2.4 * (noise2(seed, a / 9.0, b / 9.0) - 0.5);
        return (1 - round) * std::min(ru, rv) + rough;
    }
    double round(double a, double b) const {
        const double t = std::atan2((b - v) / rv, (a - u) / ru) / (2 * kPi) + 1.0 - start;
        return t - std::floor(t);
    }
    // The floor below the ground in half blocks. Each terrace is level for most of its way round, then slopes down to
    // the start of the next one, so that lorries can drive from the rim to the bottom.
    int halves_down(double a, double b) const {
        const double in = inside(a, b);
        if (in < 0) {
            return 0;
        }
        const double way = round(a, b), band = std::floor(in / kTerrace - way + 1);
        constexpr double kSlopeFrom = 0.66;
        const double depth = std::max(0.0, band - 1 + (band >= 1 ? clamp01((way - kSlopeFrom) / (1 - kSlopeFrom)) : 0)) * kStepDown;
        return static_cast<int>(std::floor(2 * std::min(depth, static_cast<double>(terraces * kStepDown))));
    }
};

}  // namespace

std::vector<Vec3> build_quarry(World& world, const Site& site) {
    Rng pick(site.seed);
    Works s = Works::on(world, site, pick.chance(0.5));
    const int L = s.length(), D = s.depth();
    const Mix ground = world.mix({{"coarse_dirt", 3}, {"gravel", 3}, {"packed_mud", 1}, {"andesite", 1}});
    for (int v = 1; v < D - 1; ++v) {
        for (int u = 1; u < L - 1; ++u) {
            if (noise2(site.seed ^ 3, u / 7.0, v / 7.0) < 0.8 || std::min({u, v, L - 1 - u, D - 1 - v}) < 5) {
                s.set(u, 0, v, ground);
            }
        }
    }
    const int deepest = (site.ground - bottom_y - 4) / kStepDown;
    const Pit pit{41, (D - 1) / 2.0, 34, D / 2.0 - 7, std::min(4, deepest), pick.unit(), pick.bits()};

    // Dig, and show the layers of rock in the walls.
    static constexpr std::array<std::array<std::string_view, 6>, 3> kLayers{{
        {"stone", "andesite", "tuff", "stone", "smooth_basalt", "deepslate"},
        {"sandstone", "smooth_sandstone", "calcite", "diorite", "stone", "andesite"},
        {"granite", "red_sandstone", "terracotta", "granite", "stone", "tuff"},
    }};
    const auto& layers = pick.of(kLayers);
    std::array<Mix, 6> rock;
    for (std::size_t i = 0; i < rock.size(); ++i) {
        rock[i] = world.mix({{layers[i], 8}, {layers[(i + 1) % layers.size()], 1}, {"cobblestone", 0.6}});
    }
    const std::array<Mix, 3> slabs{world.mix({{"cobblestone_slab[type=bottom]", 1}}), world.mix({{"sandstone_slab[type=bottom]", 1}}), world.mix({{"granite_slab[type=bottom]", 1}})};
    const Mix& half_step = slabs[static_cast<std::size_t>(&layers - kLayers.data())];
    const Mix road = world.mix({{"gravel", 5}, {"packed_mud", 1}, {"coarse_dirt", 1}});
    const int bottom = 2 * kStepDown * pit.terraces;
    for (int v = 2; v < D - 2; ++v) {
        for (int u = 2; u < L - 2; ++u) {
            const int halves = pit.halves_down(u, v);
            const double in = pit.inside(u, v);
            if (in < -1.5) {
                continue;
            }
            const int floor = -((halves + 1) / 2);
            for (int y = 0; y > floor; --y) {
                s.clear(u, y, v, u, y, v);
            }
            // Rock below every surface, so that no soil shows in the walls.
            for (int y = std::min(floor, -1); y > floor - 8 && site.ground + y > bottom_y; --y) {
                const double tilt = 1.6 * noise2(pit.seed ^ 9, u / 22.0, v / 22.0) + (u + v) * 0.02;
                const auto layer = static_cast<std::size_t>(std::max(0.0, (-y + 3 * tilt) / 3.2)) % rock.size();
                s.set(u, y, v, rock[layer]);
            }
            if (halves == bottom) {
                s.set(u, floor, v, noise2(pit.seed ^ 5, u / 5.0, v / 5.0) < 0.55 ? road : rock[2]);
            } else if (halves > 0 || in >= 0) {
                const double band = in / kTerrace - pit.round(u, v);
                const double across = band - std::floor(band);
                if (across > 0.12 && across < 0.8) {
                    s.set(u, floor, v, road);
                }
            }
            if (halves % 2 == 1) {
                s.set(u, floor + 1, v, half_step);
            }
        }
    }
    // Loose stones lie at the foot of each wall, and boulders mark the drop.
    for (int v = 3; v < D - 3; ++v) {
        for (int u = 3; u < L - 3; ++u) {
            const int here = pit.halves_down(u, v);
            if (here % 2 == 1 || pit.inside(u, v) < 1) {
                continue;
            }
            int highest = here, lowest = here;
            for (const Side side : all_sides) {
                const int other = pit.halves_down(u + du(side), v + dv(side));
                highest = std::min(highest, other);
                lowest = std::max(lowest, other);
            }
            const double roll = unit_at(pit.seed, u, 3, v);
            const int floor = -(here / 2);
            if (here - highest > 5 && roll < 0.22) {
                s.set(u, floor + 1, v, roll < 0.1 ? "cobblestone" : "cobblestone_slab[type=bottom]");
            } else if (lowest - here > 5 && (u + 2 * v) % 5 < 2) {
                s.set(u, floor + 1, v, roll < 0.5 ? "andesite" : "cobblestone_wall");
            }
        }
    }

    // At work on the bottom.
    const int cu = static_cast<int>(pit.u), cv = static_cast<int>(pit.v), low = -kStepDown * pit.terraces;
    const Frame& f = s.frame();
    Works deep(Frame(world, f.x(0, 0), site.ground + low, f.z(0, 0), f.dir(Side::front)), L, D, site.seed ^ 7);
    const Mix rubble = world.mix({{layers[1], 3}, {"cobblestone", 2}, {layers[2], 1}});
    // Only on the level bottom: further out it would cut through the way down.
    for (int v = cv - 13; v <= cv + 13; ++v) {
        for (int u = cu - 12; u <= cu + 12; ++u) {
            if (pit.halves_down(u, v) == bottom) {
                deep.clear(u, 1, v, u, 4, v);
            }
        }
    }
    deep.excavator(cu - 3, cv - 5, Side::front);
    deep.heap(cu - 3, cv - 10, 5, 4, 3, rubble);
    deep.dump_truck(cu + 4, cv - 6, Side::front, rubble);
    deep.disc(cu + 1, cv + 9, 3.2, 0, Mix(world.id("water[level=0]")));
    deep.disc(cu + 1, cv + 9, 4, -1, Mix(world.id("stone")));
    deep.box(cu - 5, 1, cv + 6, cu - 5, 1, cv + 7, "yellow_concrete");  // the pump that keeps it dry
    deep.set(cu - 5, 2, cv + 6, "iron_bars");

    // Halfway: a drill on a terrace is set where the terrace is level.
    // On the rim: stone is tipped, crushed, sieved and heaped by size.
    const int pu = L - 30;
    s.yard(pu - 2, 8, L - 7, D - 9, world.mix({{"gravel", 3}, {"light_gray_concrete", 1}, {"andesite", 2}}));
    const Mix plate = Mix(world.id("light_gray_concrete"));
    const int cr = D / 2 + 8;
    s.box(pu, 1, cr, pu + 8, 6, cr + 8, "polished_andesite");
    s.walls(pu, 7, cr, pu + 8, 13, cr + 8, plate);
    s.clear(pu + 1, 1, cr + 1, pu + 7, 5, cr + 7);
    s.box(pu + 1, 6, cr + 1, pu + 7, 6, cr + 7, "smooth_stone_slab[type=top]");
    for (const int u : {pu, pu + 4, pu + 8}) {
        for (const int v : {cr, cr + 4, cr + 8}) {
            if (u != pu + 4 || v != cr + 4) {
                s.box(u, 1, v, u, 14, v, "yellow_concrete");
            }
        }
    }
    s.box(pu - 1, 14, cr - 1, pu + 9, 14, cr + 9, "polished_deepslate_slab[type=bottom]");
    s.box(pu + 2, 9, cr, pu + 2, 11, cr, "light_blue_stained_glass");
    s.box(pu + 6, 9, cr, pu + 6, 11, cr, "light_blue_stained_glass");
    s.box(pu + 3, 1, cr, pu + 5, 3, cr, "air");
    s.box(pu + 3, 2, cr + 3, pu + 5, 5, cr + 5, "iron_block");  // the jaws
    s.box(pu + 3, 1, cr + 3, pu + 5, 1, cr + 5, "polished_deepslate");
    s.steps(pu + 1, cr + 6, 0, Side::right, 6, 2, "polished_andesite", false);
    s.clear(pu + 7, 6, cr + 5, pu + 7, 7, cr + 5);
    s.set(pu + 7, 6, cr + 5, "smooth_stone_slab[type=top]");
    s.set(pu + 4, 12, cr + 4, "lantern[hanging=true]");
    s.set(pu + 4, 13, cr + 4, "smooth_stone");
    // A ramp of rubble up to the hopper at its back, and belts out to the heaps.
    s.conveyor(pu + 4, 4, cr - 1, pu + 4, 11, 26, "gravel", false);
    s.heap(pu + 4, 20, 8, 8, 9, world.mix({{"andesite", 3}, {"stone", 1}}));
    s.conveyor(pu + 9, 4, cr + 4, L - 8, 8, cr + 4, "gravel", false);
    s.heap(pu + 5, D - 17, 8, 7, 6, world.mix({{layers[0], 3}, {"cobblestone", 1}}));
    s.heap(L - 12, 30, 5, 6, 5, world.mix({{"smooth_sandstone", 3}, {"sandstone", 2}}));
    s.dump_truck(pu + 16, 12, Side::front, rubble);
    s.excavator(L - 12, D - 26, Side::back);

    // The weighing hut, and lamps round the rim.
    const Hall hut{L - 16, D / 2 - 7, L - 8, D / 2, 4, Roofing::flat};
    HallLook look;
    look.wall = Mix(world.id("white_concrete"));
    look.base = s.concrete;
    look.stripe = Mix(world.id("yellow_concrete"));
    look.pier = "light_gray_concrete";
    look.slab = "smooth_stone";
    look.window = "light_blue_stained_glass";
    look.roof = "smooth_stone";
    look.bay = 8;
    s.hall(hut, look);
    s.door(hut, Side::left, D / 2 - 4);
    s.desk(L - 11, D / 2 - 3, Side::front);
    s.set(L - 12, 4, D / 2 - 3, "lantern[hanging=true]");
    s.box(L - 13, 2, D / 2 - 7, L - 11, 3, D / 2 - 7, "light_blue_stained_glass");
    s.fence("spruce_log[axis=y]", "iron_bars", 2);
    for (int i = 0; i < 12; ++i) {
        const double a = i * kPi / 6;
        const int u = static_cast<int>(std::lround(pit.u + (pit.ru + 3) * std::cos(a))), v = static_cast<int>(std::lround(pit.v + (pit.rv + 3) * std::sin(a)));
        if (pit.inside(u, v) < -1 && s.get(u, 1, v) == air) {
            s.box(u, 1, v, u, 3, v, "polished_deepslate_wall");
            s.set(u, 4, v, "lantern[hanging=false]");
        }
    }
    s.visit(cu + 7, low + 1, cv + 2);  // the bottom
    s.visit(pu + 6, 7, cr + 2);        // the crusher's floor
    s.visit(L - 12, 1, D / 2 - 5);
    s.open_gate(site, 3);
    s.trees(30);
    s.meadow();
    return s.visits;
}

// ---------------------------------------------------------------------------------------------------- oil

namespace {

void column(Works& s, int u, int v, double radius, int high, std::string_view band) {
    const Mix skin = s.world().mix({{"white_concrete", 4}, {"light_gray_concrete", 1}});
    s.disc(u, v, radius + 2, 0, s.concrete);
    s.ring(u, v, radius + 1, 1, 2, Mix(s.world().id("polished_andesite")));
    for (int y = 1; y <= high; ++y) {
        s.ring(u, v, y > high * 2 / 3 && radius > 2.5 ? radius - 0.7 : radius, y, y, y % 9 == 0 ? Mix(s.world().id(band)) : skin);
    }
    s.disc(u, v, radius - 0.7, high, skin);
    s.disc(u, v, radius - 1.2, high + 1, Mix(s.world().id("smooth_quartz_slab[type=bottom]")));
    // Round platforms, with a ladder from each to the next.
    const int out = static_cast<int>(std::floor(radius)) + 1;
    for (int y = 9; y < high; y += 9) {
        const double r = radius + 2;
        for (int b = -out - 2; b <= out + 2; ++b) {
            for (int a = -out - 2; a <= out + 2; ++a) {
                const double d = std::hypot(a, b);
                if (d <= r && d > radius && s.get(u + a, y, v + b) == air) {
                    s.set(u + a, y, v + b, "polished_deepslate_slab[type=top]");
                }
            }
        }
        s.ring(u, v, r + 0.1, y + 1, y + 1, Mix(s.world().id("iron_bars")));
        s.set(u + out + 1, y + 1, v + 1, "ochre_froglight[axis=y]");
    }
    const int last = (high - 1) / 9 * 9;
    for (int y = 1; y <= last; ++y) {
        s.set(u, y, v - out + 1, s.get(u, y, v - out + 1) == air ? "white_concrete" : std::string_view(s.world().state(s.get(u, y, v - out + 1))).substr(10));
        s.set(u, y, v - out, s.facing("ladder", Side::front));
    }
    s.clear(u, 1, v - out - 1, u, 2, v - out - 1);
}

void flare(Works& s, int u, int v, int high) {
    s.disc(u, v, 4, 0, s.concrete);
    for (int y = 1; y <= high; ++y) {
        s.set(u, y, v, y % 8 == 0 ? "red_concrete" : "light_gray_concrete");
        const int spread = y < high * 2 / 3 ? 2 - 2 * y / high : 0;
        if (spread > 0) {
            for (const int a : {-spread, spread}) {
                for (const int b : {-spread, spread}) {
                    s.set(u + a, y, v + b, "iron_bars");
                }
                if (y % 5 == 0) {
                    s.box(u - spread, y, v + a, u + spread, y, v + a, "iron_bars");
                    s.box(u + a, y, v - spread, u + a, y, v + spread, "iron_bars");
                }
            }
        }
    }
    s.disc(u, v, 1, high, Mix(s.world().id("blackstone")));
    s.set(u, high + 1, v, s.facing("campfire", Side::front, "lit=true,signal_fire=false,waterlogged=false"));
    // The flame leans in the wind.
    s.set(u, high + 2, v, "shroomlight");
    s.set(u, high + 3, v, "shroomlight");
    s.set(u + 1, high + 3, v, "orange_stained_glass");
    s.set(u + 1, high + 4, v, "shroomlight");
    s.set(u, high + 4, v, "orange_stained_glass");
    s.set(u + 1, high + 5, v, "orange_stained_glass");
    s.set(u + 2, high + 5, v, "orange_stained_glass");
    s.set(u + 2, high + 6, v, "yellow_stained_glass");
}

// An open steel frame of several floors with vessels standing in it.
void process_frame(Works& s, int u0, int v0, int u1, int v1, int floors) {
    constexpr int kFloor = 7;
    for (int k = 1; k <= floors; ++k) {
        s.box(u0, k * kFloor, v0, u1, k * kFloor, v1, "polished_deepslate_slab[type=top]");
        s.walls(u0, k * kFloor + 1, v0, u1, k * kFloor + 1, v1, "iron_bars");
        s.walls(u0, k * kFloor, v0, u1, k * kFloor, v1, "yellow_concrete");
    }
    for (int u = u0; u <= u1; u += (u1 - u0) / 2) {
        for (const int v : {v0, v1}) {
            s.box(u, 1, v, u, floors * kFloor, v, "gray_concrete");
        }
    }
    for (int k = 0; k < floors; ++k) {
        const bool right = k % 2 == 0;
        // Every other flight lies further back, or it would run into the one below.
        s.steps(right ? u0 + 2 : u0 + 9, right ? v0 + 1 : v0 + 4, k * kFloor, right ? Side::right : Side::left, kFloor, 2, "polished_andesite", false);
        // What stands on this floor.
        const Works floor(Frame(s.world(), s.frame().x(0, 0), s.frame().y() + k * kFloor, s.frame().z(0, 0), s.frame().dir(Side::front)), s.length(), s.depth(), 1);
        floor.drum(u0 + 3, v1 - 3, true, u1 - u0 - 6, 1 + k % 2, 3, Mix(s.world().id(k % 2 == 0 ? "white_concrete" : "light_gray_concrete")), k % 2 == 0 ? "green_concrete" : "red_concrete");
        floor.set(u1 - 2, 6, v0 + 2, "lantern[hanging=true]");
        floor.set(u0 + 2, 6, v1 - 1, "lantern[hanging=true]");
    }
}

}  // namespace

std::vector<Vec3> build_oil_works(World& world, const Site& site) {
    Works s = Works::on(world, site, Rng(site.seed).chance(0.5));
    const int L = s.length(), D = s.depth(), right = L - 180, back = D - 120;
    s.yard(8, 8, L - 9, D - 9, s.concrete);
    s.fence("andesite_wall", "iron_bars", 3);
    s.ring_road(2, 5);

    // Storage tanks, each pair within a low wall that would hold what they spill.
    static constexpr std::array kBands{"red_concrete", "green_concrete", "blue_concrete", "yellow_concrete"};
    for (int row = 0; row < 3; ++row) {
        const int cv = 27 + row * (33 + back / 2);
        const std::string_view band = kBands[static_cast<std::size_t>(row + s.rng.pick(0, 1))];
        s.yard(10, cv - 14, 68, cv + 14, s.gravel);
        s.walls(10, 1, cv - 14, 68, 1, cv + 14, "smooth_stone");
        s.walls(10, 2, cv - 14, 68, 2, cv + 14, "smooth_stone_slab[type=bottom]");
        for (int i = 0; i < 2; ++i) {
            const double r = s.rng.pick(8, 10);
            const Mix skin = world.mix({{"white_concrete", 7}, {"light_gray_concrete", 1}});
            s.tank(24 + i * 29, cv, r, s.rng.pick(9, 14), skin, band, "smooth_quartz");
            const int from = 24 + i * 29;
            s.pipe({{from, 2, cv + static_cast<int>(r) + 2}, {from, 2, cv + 13}, {70, 2, cv + 13}, {70, 7, cv + 13}, {74, 7, cv + 13}}, i == 0 ? "green_concrete" : "yellow_concrete", true);
        }
        // Steps over the wall.
        for (const int out : {-1, 1}) {
            s.set(39 + out * 29, 1, cv, "smooth_stone");
            s.set(39 + out * 29, 2, cv, "air");
            s.set(39 + out * 30, 1, cv, s.stair("polished_andesite", out > 0 ? Side::left : Side::right));
            s.set(39 + out * 28, 1, cv, s.stair("polished_andesite", out > 0 ? Side::right : Side::left));
        }
    }

    // The main rack of pipes, from the tanks past the columns.
    static constexpr std::array kPipes{"white_concrete", "light_gray_concrete", "green_concrete", "waxed_copper_block", "yellow_concrete"};
    for (int v = 14; v < D - 14; v += 8) {
        for (const int u : {73, 79}) {
            s.box(u, 1, v, u, 9, v, "gray_concrete");
        }
        s.box(73, 6, v, 79, 6, v, "gray_concrete");
        s.box(73, 10, v, 79, 10, v, "gray_concrete");
    }
    for (int i = 0; i < 5; ++i) {
        s.pipe({{74 + i, 7, 13}, {74 + i, 7, D - 14}}, kPipes[static_cast<std::size_t>(i)], false);
        if (i % 2 == 0) {
            s.pipe({{74 + i, 11, 13}, {74 + i, 11, D - 14}}, kPipes[static_cast<std::size_t>(i + 1) % 5], false);
        }
    }

    // Columns of different heights, tied together by pipes.
    struct Tall {
        int u, v;
        double r;
        int high;
    };
    const int most = top_y - 10 - site.ground;
    const std::array talls{Tall{90, 88, 3.4, std::min(most, s.rng.pick(42, 50))}, Tall{104, 92, 2.6, std::min(most, s.rng.pick(28, 36))},
                           Tall{117, 87, 3.4, std::min(most, s.rng.pick(34, 42))}, Tall{129, 93, 2.2, std::min(most, s.rng.pick(22, 28))}};
    for (std::size_t i = 0; i < talls.size(); ++i) {
        const Tall& t = talls[i];
        column(s, t.u, t.v, t.r, t.high, i % 2 == 0 ? "light_gray_concrete" : "red_concrete");
        // Vapour leaves at the top and comes down to the rack.
        s.pipe({{t.u, t.high + 1, t.v}, {t.u, t.high + 3, t.v}, {t.u, t.high + 3, t.v + 6}, {t.u, 8 + static_cast<int>(i), t.v + 6}, {79, 8 + static_cast<int>(i), t.v + 6}},
               kPipes[i % kPipes.size()], false);
    }
    process_frame(s, 86, 58, 108, 74, 3);
    process_frame(s, 113, 60, 131, 74, 2);
    // The furnace that heats the crude oil.
    s.box(86, 1, 44, 100, 9, 53, world.mix({{"waxed_exposed_cut_copper", 4}, {"brown_terracotta", 1}}));
    s.walls(86, 5, 44, 100, 5, 53, "polished_deepslate");
    for (const int u : {86, 93, 100}) {
        s.box(u, 1, 43, u, 10, 43, "gray_concrete");
        s.box(u, 1, 54, u, 10, 54, "gray_concrete");
    }
    for (int u = 88; u < 100; u += 3) {
        s.box(u, 2, 44, u + 1, 2, 44, "orange_stained_glass");
        s.box(u, 2, 45, u + 1, 2, 45, "shroomlight");
    }
    s.box(86, 10, 44, 100, 10, 53, "polished_deepslate_slab[type=bottom]");
    s.chimney(93, 49, 2.2, 1.6, std::min(34, most), Mix(world.id("light_gray_concrete")), "red_concrete");
    s.box(93, 9, 49, 93, 10, 49, "gray_concrete");
    for (int k = 0; k < 4; ++k) {
        s.drum(106, 45 + k * 3, true, 16, 1, 2, Mix(world.id(k % 2 == 0 ? "white_concrete" : "light_gray_concrete")), "green_concrete");
    }

    // Gas in balls, and lorries being filled.
    const Mix white = world.mix({{"white_concrete", 1}});
    s.ball(151 + right, 24, 8, 4, white);
    s.ball(151 + right, 46, 8, 4, white);
    s.pipe({{151 + right, 4, 24}, {151 + right, 2, 24}, {138 + right, 2, 24}, {138 + right, 2, 46}, {151 + right, 2, 46}, {151 + right, 4, 46}}, "yellow_concrete", true);
    s.yard(136 + right, 60, L - 9, 84, s.asphalt);
    for (const int u : {140 + right, 154 + right, L - 12}) {
        for (const int v : {64, 78}) {
            s.box(u, 1, v, u, 6, v, "white_concrete");
        }
    }
    s.box(138 + right, 7, 62, L - 10, 7, 80, "smooth_stone_slab[type=bottom]");
    s.walls(138 + right, 7, 62, L - 10, 7, 80, "red_concrete");
    for (const int u : {147 + right, 161 + right}) {
        s.box(u + 3, 1, 68, u + 3, 2, 74, "smooth_stone");
        s.set(u + 3, 3, 71, "iron_bars");
        s.box(u, 5, 70, u, 6, 70, "iron_chain[axis=y]");
        s.set(u, 6, 74, "lantern[hanging=true]");
        s.lorry(u, 65, Side::front, Load::tank, paint(s.rng));
    }
    flare(s, L - 19, D - 19, std::min(most - 4, s.rng.pick(44, 54)));
    s.pipe({{L - 19, 3, D - 20}, {L - 19, 3, D - 24}, {136 + right, 3, D - 24}, {136 + right, 8, D - 24}, {80, 8, D - 24}}, "light_gray_concrete", true);

    // The control room and laboratory.
    HallLook look;
    look.wall = s.brick;
    look.base = Mix(world.id("polished_andesite"));
    look.stripe = Mix(world.id("white_concrete"));
    look.pier = "light_gray_concrete";
    look.slab = "smooth_quartz";
    look.window = "light_blue_stained_glass";
    look.roof = "smooth_stone";
    look.floor = "polished_diorite";
    look.bay = 5;
    const Hall room{86, 14, 112, 28, 6, Roofing::flat};
    s.hall(room, look);
    s.lights_under(room, 7);
    s.door(room, Side::front, 99);
    s.door(room, Side::back, 104);
    s.roof_plant(88, 16, 110, 26, 8);
    for (int u = 89; u < 97; ++u) {
        s.set(u, 1, 24, s.stair("smooth_quartz", Side::back, true));
        s.box(u, 1, 27, u, 3, 27, u % 2 == 0 ? "light_gray_concrete" : "black_glazed_terracotta[facing=north]");
        s.set(u, 4, 27, u % 3 == 0 ? "waxed_copper_bulb[lit=true,powered=false]" : "light_gray_concrete");
    }
    for (int u = 102; u < 111; u += 4) {
        s.desk(u, 20, Side::front);
    }
    const BlockId grass = world.id("grass_block[snowy=false]");
    s.yard(84, 9, 97, 12, Mix(grass));
    s.yard(102, 9, 114, 12, Mix(grass));
    s.yard(116, 10, 134 + right, 38, s.asphalt);
    for (int u = 118; u < 133 + right; u += 4) {
        s.box(u - 1, 0, 13, u - 1, 0, 18, "white_concrete");
        if (s.rng.chance(0.75)) {
            s.car(u, 14, Side::front, paint(s.rng));
        }
    }
    for (int u = 20; u < L - 10; u += 24) {
        s.lamp(u, 8, Side::front, 6);
        s.lamp(u, D - 9, Side::back, 6);
    }
    s.visit(99, 1, 18);
    s.visit(108, 1, 25);
    for (int k = 1; k <= 3; ++k) {
        s.visit(106, k * 7 + 1, 60);
    }
    s.visit(130, 15, 62);
    s.visit(talls[0].u, 1 + (talls[0].high - 1) / 9 * 9, talls[0].v + 5);  // the top platform of the tallest column
    s.visit(38, 1, 27);  // within a tank's wall
    s.open_gate(site, 3);
    s.trees(40);
    s.meadow();
    return s.visits;
}

}  // namespace industry
