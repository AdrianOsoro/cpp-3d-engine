// Where electricity comes from: a coal-fired power station, a wind farm and a solar farm.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "country/industry_kit.hpp"

namespace industry {

namespace {

constexpr double kPi = std::numbers::pi;

// A hyperboloid shell on slanting legs, open at the top, with a water basin inside.
void cooling_tower(Works& s, int cu, int cv, double foot, int high) {
    World& w = s.world();
    const Mix shell = w.mix({{"light_gray_concrete", 1}});
    const Mix stained = w.mix({{"smooth_stone", 2}, {"andesite", 3}});
    constexpr int kLegs = 8;
    const double throat = foot * 0.56, waist = high * 0.72, curve = waist / std::sqrt(std::pow(foot / throat, 2) - 1);
    const auto radius = [&](double y) { return throat * std::sqrt(1 + std::pow((y - waist) / curve, 2)); };
    s.disc(cu, cv, foot + 2, 0, s.concrete);
    const int reach = static_cast<int>(foot) + 2;
    const std::uint64_t streaks = s.rng.bits();
    for (int y = kLegs; y <= high; ++y) {
        const double outer = radius(y), inner = std::min(outer, radius(y + 1)) - 1.05;
        for (int b = -reach; b <= reach; ++b) {
            for (int a = -reach; a <= reach; ++a) {
                const double d = std::hypot(a, b);
                if (d > outer || d <= inner) {
                    continue;
                }
                const double angle = std::atan2(b, a);
                const bool streak = noise2(streaks, angle * 9 + 40, y / 34.0) > 0.62 + 0.2 * y / high;
                const bool rim = y >= high - 1 || y == kLegs;
                s.set(cu + a, y, cv + b, rim ? Mix(w.id("smooth_stone")) : streak ? stained : shell);
            }
        }
    }
    // Pairs of legs lean towards each other.
    constexpr int kPairs = 18;
    for (int i = 0; i < kPairs; ++i) {
        for (const int lean : {-1, 1}) {
            for (int y = 1; y < kLegs; ++y) {
                const double t = static_cast<double>(y) / kLegs;
                const double a = (i + 0.5 * lean * t) * 2 * kPi / kPairs;
                const double r = lerp(foot + 1, radius(kLegs) - 0.5, t);
                s.set(cu + static_cast<int>(std::lround(r * std::cos(a))), y, cv + static_cast<int>(std::lround(r * std::sin(a))), "smooth_stone");
            }
        }
    }
    // The basin, with a walkway across it and sprays above.
    const double pool = foot - 4;
    s.disc(cu, cv, pool, -1, s.concrete);
    s.disc(cu, cv, pool, 0, Mix(w.id("water[level=0]")));
    s.ring(cu, cv, pool + 1, 1, 1, Mix(w.id("smooth_stone_slab[type=bottom]")));
    const int p = static_cast<int>(pool) + 1;
    s.box(cu - p, 0, cv - 1, cu + p, 0, cv + 1, "smooth_stone");
    s.clear(cu - p, 1, cv - 1, cu + p, 1, cv + 1);
    for (int a = -p + 2; a < p - 1; a += 4) {
        for (int b = -p + 2; b < p - 1; b += 4) {
            if (std::hypot(a, b) < pool - 1 && std::abs(b) > 1) {
                s.box(cu + a, 0, cv + b, cu + a, kLegs + 1, cv + b, "andesite_wall");
            }
        }
    }
    for (int y : {kLegs + 2}) {
        for (int a = -p; a <= p; ++a) {
            for (int b = -p; b <= p; ++b) {
                if (std::hypot(a, b) < radius(y) - 1.6 && (a % 4 == 0 || b % 4 == 0)) {
                    s.set(cu + a, y, cv + b, "light_gray_concrete_slab[type=bottom]");
                }
            }
        }
    }
    // Steam leaves at the top: fires on a ledge just below the rim.
    const double ledge = radius(high - 6) - 1.6;
    for (int i = 0; i < 12; ++i) {
        const double a = i * 2 * kPi / 12;
        s.smoke(cu + static_cast<int>(std::lround(ledge * std::cos(a))), high - 7, cv + static_cast<int>(std::lround(ledge * std::sin(a))));
    }
    // A ladder up the outside would never be built on such a slope; warning lamps are lowered from the rim instead.
    for (int i = 0; i < 6; ++i) {
        const double a = (i + 0.5) * 2 * kPi / 6;
        s.set(cu + static_cast<int>(std::lround(radius(high) * std::cos(a))), high + 1, cv + static_cast<int>(std::lround(radius(high) * std::sin(a))), "redstone_block");
    }
}

void turbo_set(Works& s, int u, int v, std::string_view colour) {
    const Mix skin(s.world().id(std::string(colour) + "_concrete"));
    s.box(u - 1, 1, v - 2, u + 17, 1, v + 2, "smooth_stone");
    s.drum(u, v, true, 5, 2, 4, skin, "light_gray_concrete");
    s.drum(u + 5, v, true, 6, 3, 5, skin, "white_concrete");
    s.box(u + 11, 4, v, u + 12, 4, v, "iron_block");
    s.drum(u + 12, v, true, 5, 2, 4, Mix(s.world().id("light_gray_concrete")), "yellow_concrete");
    s.set(u + 17, 2, v, "polished_andesite");
    // Steam comes in from above.
    s.box(u + 7, 9, v, u + 8, 13, v, "white_concrete");
    for (int k = 0; k <= 16; k += 4) {
        s.set(u + k, 2, v - 2, "iron_bars");
        s.set(u + k, 2, v + 2, "iron_bars");
    }
}

void turbine_hall(Works& s, const Hall& h, const HallLook& look) {
    s.hall(h, look);
    s.lights_under(h, 9);
    static constexpr std::array kColours{"blue", "green", "cyan", "light_blue"};
    const std::string_view colour = s.rng.of(kColours);
    const int sets = (h.u1 - h.u0 - 6) / 19, mv = h.v0 + 7;
    for (int i = 0; i < sets; ++i) {
        turbo_set(s, h.u0 + 4 + i * 19, mv, colour);
    }
    // A travelling crane on rails along both walls.
    for (const int v : {h.v0 + 1, h.v1 - 1}) {
        s.box(h.u0 + 1, h.height - 4, v, h.u1 - 1, h.height - 4, v, "gray_concrete");
    }
    const int cu = h.u0 + s.rng.pick(20, h.u1 - h.u0 - 16);
    s.box(cu, h.height - 3, h.v0 + 1, cu + 1, h.height - 3, h.v1 - 1, "yellow_concrete");
    s.box(cu, h.height - 2, mv, cu + 1, h.height - 2, mv + 1, "gray_concrete");
    s.box(cu, h.height - 7, mv, cu, h.height - 4, mv, "iron_chain[axis=y]");
    s.set(cu, h.height - 8, mv, "iron_block");
    // The control room on a gallery at the back, reached by steps at both ends.
    const int gallery = 6, gv = h.v1 - 6;
    s.box(h.u0 + 1, gallery, gv, h.u1 - 1, gallery, h.v1 - 1, "smooth_stone_slab[type=top]");
    s.box(h.u0 + 1, gallery + 1, gv, h.u1 - 1, gallery + 1, gv, "iron_bars");
    for (int u = h.u0 + 6; u < h.u1; u += 8) {
        s.box(u, 1, gv, u, gallery - 1, gv, "polished_andesite");
    }
    for (const bool left : {true, false}) {
        const int u = left ? h.u0 + 2 : h.u1 - 2;
        s.steps(u, gv - 2, 0, left ? Side::right : Side::left, gallery, 2, "polished_andesite", false);
        const int end = left ? u + gallery - 1 : u - gallery + 1, beyond = left ? end + 1 : end - 1;
        s.box(beyond, gallery, gv - 2, beyond + (left ? 1 : -1), gallery, gv - 1, "smooth_stone_slab[type=top]");
        s.clear(beyond, gallery + 1, gv - 2, beyond + (left ? 1 : -1), gallery + 2, gv);
    }
    const int r0 = (h.u0 + h.u1) / 2 - 8, r1 = r0 + 16;
    s.walls(r0, gallery + 1, gv + 2, r1, gallery + 4, h.v1 - 1, "white_concrete");
    s.box(r0 + 1, gallery + 2, gv + 2, r1 - 1, gallery + 3, gv + 2, "light_blue_stained_glass_pane");
    s.box(r0, gallery + 5, gv + 2, r1, gallery + 5, h.v1 - 1, "smooth_stone_slab[type=bottom]");
    s.clear(r0, gallery + 1, gv + 3, r0, gallery + 2, gv + 3);
    s.clear(r1, gallery + 1, gv + 3, r1, gallery + 2, gv + 3);
    for (int u = r0 + 2; u < r1 - 1; ++u) {
        s.set(u, gallery + 1, gv + 3, u % 3 == 0 ? "smooth_quartz" : s.stair("smooth_quartz", Side::front, true));
        if (u % 3 == 1) {
            s.set(u, gallery + 1, h.v1 - 1, s.facing("observer", Side::front, "powered=false"));
            s.set(u, gallery + 2, h.v1 - 1, "waxed_copper_bulb[lit=true,powered=false]");
        } else {
            s.box(u, gallery + 1, h.v1 - 1, u, gallery + 2, h.v1 - 1, "light_gray_concrete");
        }
    }
    s.set((r0 + r1) / 2, gallery + 4, gv + 3, "lantern[hanging=true]");
    s.clear((r0 + r1) / 2, gallery + 1, gv + 3, (r0 + r1) / 2, gallery + 1, gv + 3);
}

void boiler_house(Works& s, const Hall& h, const HallLook& look) {
    World& w = s.world();
    s.hall(h, look);
    // The boiler hangs in the middle, with floors of gratings round it.
    const int b0 = h.u0 + 9, b1 = h.u1 - 9, c0 = h.v0 + 7, c1 = h.v1 - 3, top = h.height - 5;
    const Mix skin = w.mix({{"waxed_exposed_cut_copper", 5}, {"waxed_cut_copper", 2}, {"brown_terracotta", 1}});
    constexpr int kFloor = 8;
    int floors = 0;
    for (int y = kFloor; y <= top - 4; y += kFloor) {
        s.box(h.u0 + 1, y, h.v0 + 1, h.u1 - 1, y, h.v1 - 1, "polished_deepslate_slab[type=top]");
        for (int u = h.u0 + 3; u < h.u1 - 1; u += 8) {
            s.set(u, y - 1, h.v0 + 4, "lantern[hanging=true]");
            s.set(u, y - 1, h.v1 - 1, "lantern[hanging=true]");
        }
        ++floors;
    }
    s.box(b0, 3, c0, b1, top, c1, skin);
    s.clear(b0 + 1, 4, c0 + 1, b1 - 1, top - 1, c1 - 1);
    for (int u = b0; u <= b1; u += (b1 - b0) / 2) {
        for (const int v : {c0, c1}) {
            s.box(u, 1, v, u, top, v, "polished_deepslate");
        }
    }
    for (int y = 3; y <= top; y += 4) {
        s.walls(b0, y, c0, b1, y, c1, "polished_deepslate");
    }
    s.box(b0 + 1, 3, c0 + 1, b1 - 1, 3, c1 - 1, "magma_block");
    for (int u = b0 + 3; u < b1 - 2; u += 4) {
        s.box(u, 5, c0, u + 1, 5, c0, "orange_stained_glass");  // the fire seen through peepholes
        s.set(u, 1, c0, s.facing("blast_furnace", Side::front, "lit=false"));
        s.box(u, 4, c0 + 1, u + 1, 4, c0 + 1, "shroomlight");
    }
    // Pipes from the steam drum down the sides.
    for (int v = c0 + 1; v < c1; v += 2) {
        s.box(b0 - 1, 4, v, b0 - 1, top - 1, v, "white_concrete");
        s.box(b1 + 1, 4, v, b1 + 1, top - 1, v, "white_concrete");
    }
    for (int level = 0; level < floors; ++level) {
        const bool right = level % 2 == 0;
        s.steps(right ? h.u0 + 4 : h.u1 - 4, h.v0 + 2, level * kFloor, right ? Side::right : Side::left, kFloor, 2, "polished_andesite");
    }
    // A penthouse over the last ladder leads out on the roof.
    const int lu = h.u0 + 2, lv = h.v0 + 5, from = floors * kFloor + 1;
    s.box(lu, from, lv + 1, lu, h.height + 2, lv + 1, "polished_deepslate");
    s.ladder(lu, lv, from, h.height + 2, Side::back);
    s.clear(lu, h.height + 3, lv, lu, h.height + 4, lv);
}

// A lattice portal with wires through insulators.
void gantry(const Works& s, int u0, int u1, int v, int high) {
    for (const int u : {u0, u1}) {
        s.box(u, 1, v, u, high, v, "iron_bars");
        s.box(u, 1, v + 1, u, high, v + 1, "iron_bars");
        s.box(u, 0, v, u, 0, v + 1, "smooth_stone");
    }
    s.box(u0, high + 1, v, u1, high + 1, v + 1, "light_gray_concrete_slab[type=bottom]");
    for (int u = u0 + 3; u < u1 - 1; u += 4) {
        s.set(u, high, v, "brown_terracotta");
        s.set(u, high - 1, v, "iron_chain[axis=y]");
    }
}

void switchyard(Works& s, int u0, int v0, int u1, int v1) {
    s.yard(u0, v0, u1, v1, s.gravel);
    s.walls(u0, 1, v0, u1, 3, v1, "iron_bars");
    for (int u = u0; u <= u1; u += 7) {
        s.box(u, 1, v0, u, 3, v0, "andesite_wall");
        s.box(u, 1, v1, u, 3, v1, "andesite_wall");
    }
    s.clear(u0, 1, (v0 + v1) / 2 - 1, u0, 3, (v0 + v1) / 2 + 1);
    const int bays = 3, step = (v1 - v0 - 8) / (bays - 1);
    for (int i = 0; i < bays; ++i) {
        gantry(s, u0 + 5, u1 - 5, v0 + 3 + i * step, 11);
    }
    // Bus bars run from gantry to gantry.
    for (int u = u0 + 8; u < u1 - 6; u += 4) {
        for (int v = v0 + 3; v <= v0 + 3 + 2 * step; ++v) {
            const int in = (v - v0 - 3) % step, sag = in > 2 && in < step - 2 ? 1 : 0;
            s.set_if_air(u, 9 - sag, v, s.along("iron_chain", false));
        }
        // Breakers below: porcelain posts in rows.
        for (const int v : {v0 + 8, v0 + 3 + step + 5}) {
            s.set(u, 1, v, "smooth_stone");
            s.box(u, 2, v, u, 4, v, "brown_terracotta");
            s.set(u, 5, v, "iron_block");
            s.set(u, 1, v + 2, "smooth_stone");
            s.box(u, 2, v + 2, u, 4, v + 2, "brown_terracotta");
            s.set(u, 5, v + 2, "iron_block");
            s.set(u, 5, v + 1, s.along("iron_chain", false));
        }
    }
}

}  // namespace

constexpr int kYardDepth = 26;     // of the part of the switchyard with gantries; the lines' own posts stand behind it
constexpr int kOutletV = 44;

std::array<Outlet, 2> outlets_of(const Site& site) {
    const SiteGate corner = corner_of(site, Rng(site.seed).chance(0.5));
    const Dir right = turn(corner.out, -1), back = opposite(corner.out);
    const int extra = std::max(site.width(), site.depth()) - 180;
    const auto at = [&](int u, Dir way) {
        return Outlet{corner.x + dx(right) * u + dx(back) * kOutletV, corner.z + dz(right) * u + dz(back) * kOutletV, way};
    };
    return {at(162 + extra, right), at(140 + extra, corner.out)};
}

std::vector<Vec3> build_power_station(World& world, const Site& site) {
    Works s = Works::on(world, site, Rng(site.seed).chance(0.5));
    const int L = s.length(), D = s.depth(), right = L - 180, back = D - 120;
    const int tall = std::min(82, top_y - 6 - site.ground);
    s.yard(8, 8, L - 9, D - 9, world.mix({{"light_gray_concrete", 3}, {"smooth_stone", 2}, {"gravel", 2}, {"andesite", 1}}));
    // Lawns under the towers and by the offices.
    const BlockId grass = world.id("grass_block[snowy=false]");
    s.yard(8, 8, 55, D - 9, Mix(grass));
    s.yard(60, 10, 93, 34, Mix(grass));
    s.fence("andesite_wall", "iron_bars", 3);
    s.ring_road(2, 5);

    const int high = std::min(s.rng.pick(56, 64), tall - 8);
    cooling_tower(s, 31, 31, 20, high);
    cooling_tower(s, 31, D - 32, 20, high);

    HallLook look;
    const bool bricks = s.rng.chance(0.5);
    look.wall = bricks ? s.brick : world.mix({{"light_blue_terracotta", 1}, {"light_gray_concrete", 3}});
    look.base = world.mix({{"stone_bricks", 3}, {"polished_andesite", 1}});
    look.stripe = Mix(world.id(bricks ? "polished_granite" : "blue_concrete"));
    look.pier = bricks ? "polished_granite" : "white_concrete";
    look.slab = bricks ? "smooth_sandstone" : "smooth_quartz";
    look.window = "light_blue_stained_glass";
    look.roof = "polished_deepslate";
    const Hall hall{62, 40, 122 + right, 63, 19, Roofing::barrel};
    turbine_hall(s, hall, look);
    look.floor = "polished_andesite";
    HallLook tower = look;
    tower.wall = Mix(world.id("light_gray_concrete"));
    tower.pier = "gray_concrete";
    tower.slab = "smooth_stone";
    tower.stripe = look.stripe;
    tower.roof = "smooth_stone";
    const Hall boiler{70, 66, 110, 89, 38, Roofing::flat};
    boiler_house(s, boiler, tower);
    s.roof_plant(76, 68, 108, 87, 40);
    // The two halls are one inside.
    for (const int u : {76, 100}) {
        s.clear(u, 1, 62, u + 3, 3, 67);
        s.box(u, 0, 62, u + 3, 0, 67, "smooth_stone");
        s.box(u, 4, 64, u + 3, 4, 65, "smooth_stone");
    }
    s.gateway(hall, Side::right, 48, 5, 6);
    s.door(hall, Side::front, 69);
    s.door(hall, Side::front, 111);
    s.door(boiler, Side::left, 80);
    s.gateway(boiler, Side::right, 82, 4, 5);

    // Smoke is cleaned in the boxes behind the boilers, then goes up the chimneys.
    const int stacks = s.rng.pick(1, 2), cv = D - 17;
    for (int i = 0; i < stacks; ++i) {
        const int cu = stacks == 1 ? 90 : 78 + i * 23;
        s.box(cu - 5, 3, 91, cu + 5, 11, cv - 8, Mix(world.id("light_gray_concrete")));
        for (int u = cu - 5; u <= cu + 5; u += 5) {
            s.box(u, 1, 91, u, 11, 91, "gray_concrete");
            s.box(u, 1, cv - 8, u, 11, cv - 8, "gray_concrete");
        }
        s.box(cu - 5, 12, 91, cu + 5, 12, cv - 8, "smooth_stone_slab[type=bottom]");
        s.box(cu - 1, 7, cv - 8, cu + 1, 10, cv - 3, "light_gray_concrete");
        s.box(cu - 1, 7, 88, cu + 1, 10, 91, "light_gray_concrete");
        s.chimney(cu, cv, 4.6, 2.9, tall - i * 6, world.mix({{"light_gray_concrete", 3}, {"smooth_stone", 1}}), i % 2 == 0 ? "red_concrete" : "white_concrete");
    }

    // Coal: a heap, a hopper, and belts up into the bunkers.
    const Mix coal = world.mix({{"coal_block", 8}, {"black_concrete", 1}, {"blackstone", 1}});
    const int hu = 151 + right, hv = 80;
    s.yard(128 + right, 54, L - 9, D - 9, world.mix({{"gray_concrete", 2}, {"blackstone", 1}, {"gravel", 2}}));
    s.heap(hu, hv, 19, 25, 11, coal);
    s.heap(hu - 6, hv + 20 + back, 9, 8, 5, coal);
    const int bu = 125 + right;
    s.conveyor(bu, 3, D - 11, bu, 19, 74, "coal_block", true);
    s.walls(bu - 3, 1, 66, bu + 3, 28, 73, tower.wall);
    for (const int u : {bu - 3, bu + 3}) {
        for (const int v : {66, 73}) {
            s.box(u, 1, v, u, 29, v, "gray_concrete");
        }
    }
    s.box(bu - 3, 29, 66, bu + 3, 29, 73, "smooth_stone_slab[type=bottom]");
    s.box(bu - 1, 24, 66, bu + 1, 25, 66, "light_blue_stained_glass");
    s.box(bu - 1, 10, 66, bu + 1, 11, 66, "light_blue_stained_glass");
    s.clear(bu - 3, 1, 69, bu - 3, 2, 70);
    s.conveyor(bu - 4, 22, 70, 111, 29, 70, "coal_block", true);
    s.walls(bu - 2, 1, D - 13, bu + 2, 2, D - 9, "yellow_concrete");
    s.excavator(hu - 14, hv - 27, Side::back);
    s.dump_truck(133 + right, D - 20, Side::front, coal);

    // Electricity leaves through the switchyard.
    switchyard(s, 128 + right, 10, L - 10, 10 + kYardDepth);
    s.yard(128 + right, 11 + kYardDepth, L - 10, 51, s.gravel);
    for (int i = 0; i < 3; ++i) {
        s.transformer(98 + i * 10, 34);
        s.pipe({{98 + i * 10, 7, 34}, {98 + i * 10, 9, 34}, {98 + i * 10, 9, 38}}, "iron_chain", false);
        if (i < 2) {
            s.box(103 + i * 10, 1, 31, 103 + i * 10, 5, 37, "smooth_stone");  // blast walls
        }
    }

    // Cooling water.
    for (const int v : {46, 54}) {
        s.pipe({{61, 2, v}, {56, 2, v}, {56, 2, v < 50 ? 35 : D - 36}, {49, 2, v < 50 ? 35 : D - 36}}, "green_concrete", true);
        s.pipe({{61, 3, v}, {57, 3, v}, {57, 3, v < 50 ? 36 : D - 35}, {49, 3, v < 50 ? 36 : D - 35}}, "green_concrete", false);
    }
    const Hall pumps{20, D / 2 - 5, 40, D / 2 + 5, 6, Roofing::gable};
    HallLook small = look;
    small.bay = 5;
    s.hall(pumps, small);
    s.lights_under(pumps, 7);
    s.door(pumps, Side::right, D / 2);
    for (int u = 23; u < 36; u += 5) {
        s.drum(u, D / 2, false, 4, 1, 2, Mix(world.id("green_concrete")), "yellow_concrete");
    }

    // Offices, cars and trees.
    const Hall office{64, 14, 90, 27, 9, Roofing::flat};
    HallLook desk = look;
    desk.bay = 5;
    desk.floor = "birch_planks";
    desk.wall = Mix(world.id("white_concrete"));
    s.hall(office, desk);
    s.box(65, 4, 15, 89, 4, 26, "smooth_stone_slab[type=top]");
    s.door(office, Side::front, 77, "spruce");
    s.steps(66, 24, 0, Side::right, 4, 2, "birch");
    for (int u = 68; u < 88; u += 5) {
        s.desk(u, 20, Side::front);
        s.set(u, 3, 18, "lantern[hanging=true]");
        s.set(u, 5, 17, s.stair("smooth_quartz", Side::front, true));
        s.set(u, 6, 17, "potted_fern");
        s.set(u, 5, 18, s.stair("dark_oak", Side::back));
        s.set(u, 9, 20, "lantern[hanging=true]");
    }
    s.yard(94, 11, 122 + right, 27, s.asphalt);
    for (int u = 96; u < 120 + right; u += 4) {
        s.box(u - 1, 0, 20, u - 1, 0, 25, "white_concrete");
        if (s.rng.chance(0.7)) {
            s.car(u, 21, Side::front, paint(s.rng));
        }
    }
    for (int u = 20; u < L - 10; u += 24) {
        s.lamp(u, 8, Side::front, 6);
        s.lamp(u, D - 9, Side::back, 6);
    }
    for (int v = 24; v < D - 12; v += 24) {
        s.lamp(8, v, Side::left, 6);
        s.lamp(L - 9, v, Side::right, 6);
    }
    s.visit(66, 1, 58);            // the turbine hall
    s.visit(90, 7, 59);            // its gallery
    s.visit(92, 7, 61);            // the control room
    for (int y = 1; y < 30; y += 8) {
        s.visit(90, y, 68);        // every floor of the boiler house
    }
    s.visit(73, 40, 78);           // and its roof
    s.visit(77, 1, 22);            // offices, both floors
    s.visit(80, 5, 22);
    s.visit(31, 1, 31);            // under a cooling tower
    s.visit(38, 1, D / 2 + 2);     // the pumps
    s.open_gate(site, 3);
    s.trees(160);
    s.meadow();
    return s.visits;
}

// ---------------------------------------------------------------------------------------------------- wind

namespace {

constexpr int kBlade = 21;

// A tapered tower one can climb inside, and three blades in the plane of u, turned by `angle`.
void turbine(const Works& s, int cu, int cv, int hub, double angle) {
    World& w = s.world();
    const Mix white = w.mix({{"white_concrete", 1}}), grey(w.id("light_gray_concrete"));
    s.disc(cu, cv, 5, 0, s.concrete);
    s.ring(cu, cv, 4.3, 1, 1, Mix(w.id("smooth_stone_slab[type=bottom]")));
    for (int y = 1; y < hub - 1; ++y) {
        const double r = lerp(3.3, 1.5, static_cast<double>(y) / hub);
        s.disc(cu, cv, r - 0.9, y, Mix(air));
        s.ring(cu, cv, r, y, y, y <= 3 ? grey : white);
    }
    // The way up: a ladder on the wall at first, then in the narrow middle.
    for (int y = 1; y < hub; ++y) {
        s.set(cu, y, cv + 1, grey);
        s.set(cu, y, cv, s.facing("ladder", Side::front));
    }
    for (int y = 14; y < hub - 6; y += 12) {
        s.set(cu + 1, y, cv, grey);
        s.set(cu + 1, y + 1, cv, "lantern[hanging=false]");
    }
    // Machine house, with a hatch and a rail on top.
    s.box(cu - 1, hub, cv - 3, cu + 1, hub + 3, cv + 6, white);
    s.clear(cu, hub, cv - 1, cu, hub + 2, cv + 5);
    s.box(cu, hub, cv + 1, cu, hub, cv + 5, grey);
    s.set(cu, hub, cv, s.facing("ladder", Side::front));
    s.set(cu, hub, cv - 1, grey);
    s.set(cu, hub + 1, cv + 5, "waxed_copper_bulb[lit=true,powered=false]");
    s.box(cu, hub + 1, cv - 3, cu, hub + 1, cv - 3, "iron_block");
    s.set(cu, hub + 4, cv + 5, "redstone_block");
    s.box(cu - 1, hub + 1, cv + 1, cu - 1, hub + 2, cv + 2, "light_blue_stained_glass");
    s.box(cu + 1, hub + 1, cv + 1, cu + 1, hub + 2, cv + 2, "light_blue_stained_glass");
    // Hub and blades stand clear of the tower.
    const int bv = cv - 5, by = hub + 1;
    s.box(cu, by, bv + 1, cu, by, bv + 1, grey);
    s.box(cu - 1, by - 1, bv, cu + 1, by + 1, bv, white);
    s.set(cu, by, bv - 1, "white_concrete");
    for (int k = 0; k < 3; ++k) {
        const double a = angle + k * 2 * kPi / 3, along_u = std::sin(a), along_y = std::cos(a);
        for (int y = -kBlade; y <= kBlade; ++y) {
            for (int u = -kBlade; u <= kBlade; ++u) {
                const double out = u * along_u + y * along_y, off = u * along_y - y * along_u;
                if (out < 0.5 || out > kBlade) {
                    continue;
                }
                // Wide near the root, narrow at the tip, with a straight leading edge.
                const double t = out / kBlade, chord = t < 0.14 ? 1.2 : lerp(2.7, 0.9, (t - 0.14) / 0.86);
                if (off > -0.75 && off < chord - 0.6) {
                    s.set(cu + u, by + y, bv, t > 0.86 ? "red_concrete" : "white_concrete");
                }
            }
        }
    }
    // Door.
    const int front = cv - 3;
    s.clear(cu, 1, front, cu, 2, front + 2);
    s.set(cu, 1, front, s.facing("waxed_oxidized_copper_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
    s.set(cu, 2, front, s.facing("waxed_oxidized_copper_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
    s.clear(cu, 1, front - 1, cu, 1, front - 1);
    s.set(cu, 3, front - 1, "smooth_stone_slab[type=bottom]");
}

}  // namespace

std::vector<Vec3> build_wind_farm(World& world, const Site& site) {
    Rng pick(site.seed);
    Works s = Works::on(world, site, pick.chance(0.5));
    const int L = s.length(), D = s.depth(), hub = std::min(pick.pick(40, 47), top_y - kBlade - 8 - site.ground);
    const auto track = [&](int u0, int v0, int u1, int v1) {
        s.box(std::max(u0, 0), 0, std::max(v0, 0), std::min(u1, L - 1), 0, std::min(v1, D - 1), s.gravel);
    };
    const SiteGate gate = gate_of(site);
    const auto [gu, gv] = s.local(gate.x, gate.z);
    // A track up the middle, with a branch to every turbine.
    const int mu = L / 2;
    track(std::min(gu, mu) - 1, std::clamp(gv, 4, D - 5) - 1, std::max(gu, mu) + 1, std::clamp(gv, 4, D - 5) + 1);
    track(gu - 1, std::min(gv, 4), gu + 1, std::clamp(gv, 4, D - 5));
    track(mu - 1, 4, mu + 1, D - 5);
    if (gv > D - 5) {
        track(gu - 1, D - 5, gu + 1, D - 1);
    }
    const double wind = pick.unit();
    struct Post {
        int u, v, hub = 0;
    };
    std::vector<Post> posts;
    const int rows = 4, step = (D - 18) / (rows - 1);
    for (int row = 0; row < rows; ++row) {
        const int v = 10 + row * step;
        if (row % 2 == 0) {
            posts.push_back({.u = kBlade + 3, .v = v});
            posts.push_back({.u = L - kBlade - 4, .v = v});
        } else {
            posts.push_back({.u = mu + pick.pick(6, 9) * (row == 1 ? 1 : -1), .v = v});
        }
    }
    for (Post& p : posts) {
        p.hub = hub - s.rng.pick(0, 3);
        track(std::min(p.u, mu), p.v - 6, std::max(p.u, mu), p.v - 5);
        track(p.u - 1, p.v - 6, p.u + 1, p.v - 3);
        turbine(s, p.u, p.v, p.hub, (wind + s.rng.unit()) * 2 * kPi);
    }
    // Each turbine's own cabinet, and the substation by the track.
    for (const Post& p : posts) {
        s.box(p.u + 5, 1, p.v - 1, p.u + 7, 2, p.v + 1, "green_concrete");
        s.box(p.u + 5, 3, p.v - 1, p.u + 7, 3, p.v + 1, "smooth_stone_slab[type=bottom]");
        s.set(p.u + 6, 1, p.v - 1, "iron_trapdoor[facing=" + std::string(name_of(s.frame().dir(Side::front))) + ",half=bottom,open=true,powered=false,waterlogged=false]");
    }
    const int su = mu + 5, sv = D - 22;
    s.yard(su, sv, su + 17, sv + 13, s.gravel);
    s.walls(su, 1, sv, su + 17, 2, sv + 13, "iron_bars");
    s.clear(su, 1, sv + 5, su, 2, sv + 7);
    s.box(mu, 0, sv + 5, su, 0, sv + 7, s.gravel);
    s.transformer(su + 5, sv + 4);
    s.transformer(su + 5, sv + 10);
    const Hall hut{su + 11, sv + 3, su + 15, sv + 10, 4, Roofing::flat};
    HallLook look;
    look.wall = Mix(world.id("white_concrete"));
    look.base = s.concrete;
    look.stripe = Mix(world.id("green_concrete"));
    look.pier = "light_gray_concrete";
    look.slab = "smooth_stone";
    look.window = "light_gray_stained_glass";
    look.roof = "smooth_stone";
    look.bay = 8;
    s.hall(hut, look);
    s.door(hut, Side::left, sv + 6);
    s.set(su + 13, 4, sv + 6, "lantern[hanging=true]");
    s.shelves(su + 14, sv + 4, su + 14, sv + 9, 1);
    // Sheep fences and hedges round the outside.
    for (int u = 0; u < L; ++u) {
        for (const int v : {0, D - 1}) {
            s.set(u, 1, v, u % 23 < 13 ? "oak_leaves[persistent=true]" : "oak_fence");
        }
    }
    for (int v = 0; v < D; ++v) {
        for (const int u : {0, L - 1}) {
            s.set(u, 1, v, v % 19 < 11 ? "oak_leaves[persistent=true]" : "oak_fence");
        }
    }
    const Dir side = turn(gate.out, 1);
    for (int k = -2; k <= 2; ++k) {
        world.set(gate.x + dx(side) * k, site.ground + 1, gate.z + dz(side) * k, std::abs(k) == 2 ? world.id("spruce_log[axis=y]") : air);
        if (std::abs(k) < 2) {
            world.set(gate.x + dx(side) * k, site.ground, gate.z + dz(side) * k, s.gravel.main());
        }
    }
    for (const Post& p : posts) {
        s.visit(p.u, 1, p.v - 2);
        s.visit(p.u, p.hub + 1, p.v + 3);  // the machine house, at the top of a long ladder
    }
    s.visit(su + 12, 1, sv + 6);
    s.trees(14);
    s.meadow();
    return s.visits;
}

// ---------------------------------------------------------------------------------------------------- sun

std::vector<Vec3> build_solar_farm(World& world, const Site& site) {
    Works s = Works::on(world, site, false);
    const int g = site.ground;
    s.fence("andesite_wall", "iron_bars", 2);
    const Mix soil = world.mix({{"grass_block[snowy=false]", 5}, {"coarse_dirt", 1}});
    const Mix lane = s.gravel;
    const SiteGate gate = gate_of(site);
    // A lane all round, one across the middle, and one from the gate.
    const int mx = (site.x0 + site.x1) / 2;
    const auto set = [&](int x, int y, int z, BlockId block) { world.set(x, g + y, z, block); };
    for (int z = site.z0 + 1; z < site.z1; ++z) {
        for (int x = site.x0 + 1; x < site.x1; ++x) {
            const int in = std::min({x - site.x0, site.x1 - x, z - site.z0, site.z1 - z});
            const bool is_lane = (in >= 2 && in <= 4) || std::abs(x - mx) <= 2;
            const BlockId under = world.get(x, g, z);
            if (is_lane) {
                set(x, 0, z, lane.at(x, g, z));
            } else if (world.state(under).contains("grass")) {
                set(x, 0, z, soil.at(x, g, z));
            }
        }
    }
    // Rows face south. Each leans back half a block for every block, on steel posts.
    const BlockId low = world.id("blue_concrete_slab[type=bottom]"), high = world.id("blue_concrete_slab[type=top]"), dark_low = world.id("black_concrete_slab[type=bottom]"),
                  dark_high = world.id("black_concrete_slab[type=top]"), rim_low = world.id("light_gray_concrete_slab[type=bottom]"),
                  rim_high = world.id("light_gray_concrete_slab[type=top]"), post = world.id("andesite_wall");
    const bool blue = site.seed % 3 != 0;
    constexpr int kPitch = 8, kDeep = 5;
    const int station_x = mx + 4, station_z = site.z1 - 21;
    const int yard_x1 = station_x + 24, yard_z0 = station_z - 2;
    for (int z = site.z0 + 7; z + kDeep < site.z1 - 5; z += kPitch) {
        for (int x = site.x0 + 7; x <= site.x1 - 7; ++x) {
            const bool aisle = std::abs(x - mx) <= 4;
            const bool station = x >= station_x - 2 && x <= yard_x1 + 2 && z + kDeep >= yard_z0 - 2;
            const int along = x - site.x0 - 7;
            if (aisle || station || along % 25 == 24) {
                continue;
            }
            for (int k = 0; k < kDeep; ++k) {
                // k = 0 is the north, upper edge.
                const int halves = 2 + (kDeep - 1 - k), y = 1 + halves / 2;
                const bool upper = halves % 2 == 1, rim = along % 25 % 6 == 0, tint = blue;
                set(x, y, z + k, rim ? (upper ? rim_high : rim_low) : tint ? (upper ? high : low) : (upper ? dark_high : dark_low));
            }
            if (along % 25 % 6 == 0) {
                for (const int k : {1, 3}) {
                    for (int y = 1; y <= (k == 1 ? 2 : 1); ++y) {
                        set(x, y, z + k, post);
                    }
                }
            }
        }
        // An inverter at the end of each row, by the lane.
        for (const int x : {mx - 4, mx + 4}) {
            if (x == mx + 4 && z + kDeep >= yard_z0 - 2) {
                continue;
            }
            set(x, 1, z + 2, world.id("white_concrete"));
            set(x, 2, z + 2, world.id("light_gray_concrete"));
            set(x, 3, z + 2, world.id("smooth_stone_slab[type=bottom]"));
            set(x, 1, z + 3, world.id("green_concrete"));
        }
    }
    // The transformer yard and a small control room with batteries in it.
    Works yard(Frame(world, station_x, g, station_z + 14, Dir::south), 22, 15, site.seed);
    yard.yard(-1, 0, 22, 15, s.concrete);
    yard.walls(-1, 1, 0, 22, 2, 15, "iron_bars");
    yard.clear(-1, 1, 6, -1, 2, 8);
    yard.transformer(4, 11);
    yard.transformer(4, 4);
    HallLook look;
    look.wall = Mix(world.id("white_concrete"));
    look.base = Mix(world.id("polished_andesite"));
    look.stripe = Mix(world.id("orange_concrete"));
    look.pier = "light_gray_concrete";
    look.slab = "smooth_stone";
    look.window = "light_blue_stained_glass";
    look.roof = "smooth_stone";
    look.bay = 5;
    const Hall hut{10, 3, 20, 12, 5, Roofing::flat};
    yard.hall(hut, look);
    yard.lights_under(hut, 5);
    yard.door(hut, Side::left, 7);
    for (int v = 4; v <= 11; v += 1) {
        yard.box(19, 1, v, 19, 2, v, v % 3 == 0 ? "iron_block" : "white_concrete");
    }
    yard.desk(14, 6, Side::front);
    // The gate joins the lane.
    s.open_gate(site, 2);
    const Dir in = opposite(gate.out), side = turn(gate.out, 1);
    for (int i = 0; i < 4; ++i) {
        for (int k = -2; k <= 2; ++k) {
            const int x = gate.x + dx(in) * i + dx(side) * k, z = gate.z + dz(in) * i + dz(side) * k;
            world.set(x, g, z, lane.at(x, g, z));
        }
    }
    yard.visit(12, 1, 7);
    yard.visit(16, 1, 9);
    s.visits = yard.visits;
    s.meadow();
    return s.visits;
}

}  // namespace industry
