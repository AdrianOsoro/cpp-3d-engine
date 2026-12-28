// Where things are made and kept: a factory, warehouses and a sawmill.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "country/industry_kit.hpp"

namespace industry {

namespace {

// A belt at waist height with goods on it, and what works on them.
void production_line(Works& s, int u0, int u1, int v, int product) {
    const auto goods = [&](int u, int stage) {
        switch (product) {
            case 0:  // cars, from a bare floor to a painted body
                s.box(u, 3, v, u + 2, 3, v, stage < 1 ? "iron_block" : "red_concrete");
                if (stage > 1) {
                    s.set(u + 1, 4, v, "black_stained_glass");
                }
                break;
            case 1:  // furniture
                s.set(u, 3, v, stage < 1 ? "oak_planks" : stage < 2 ? s.stair("oak", Side::back) : "red_wool");
                break;
            case 2:  // drinks
                s.set(u, 3, v, stage < 1 ? "glass" : stage < 2 ? "orange_stained_glass" : "barrel[facing=up,open=false]");
                s.set(u + 1, 3, v, stage < 1 ? "glass" : stage < 2 ? "orange_stained_glass" : "barrel[facing=up,open=false]");
                break;
            default:  // paint
                s.set(u, 3, v, stage < 1 ? "cauldron" : stage < 2 ? "blue_concrete" : "light_blue_shulker_box[facing=up]");
                break;
        }
    };
    for (int u = u0; u <= u1; ++u) {
        s.set(u, 1, v, u % 4 == 0 ? "gray_concrete" : "air");
        s.set(u, 2, v, "polished_deepslate_slab[type=top]");
        s.set(u, 3, v, "black_carpet");
        for (const int side : {-1, 1}) {
            s.set(u, 2, v + side, s.stair("polished_andesite", side > 0 ? Side::front : Side::back, true));
        }
    }
    const int third = (u1 - u0) / 3;
    for (int u = u0 + 2; u < u1 - 3; u += 6) {
        goods(u, (u - u0) / third);
    }
    for (int u = u0 + 9; u < u1 - 6; u += 16) {
        // A press or an oven the belt runs through.
        s.box(u, 1, v - 2, u + 3, 5, v - 2, "green_concrete");
        s.box(u, 1, v + 2, u + 3, 5, v + 2, "green_concrete");
        s.box(u, 5, v - 2, u + 3, 6, v + 2, "green_concrete");
        s.box(u, 4, v - 1, u + 3, 4, v + 1, "iron_block");
        s.box(u, 3, v - 1, u + 3, 3, v + 1, "black_carpet");
        s.box(u + 1, 2, v - 2, u + 2, 3, v - 2, "black_stained_glass");
        s.box(u, 7, v - 2, u + 3, 7, v + 2, "smooth_stone_slab[type=bottom]");
        s.set(u, 5, v - 2, "waxed_copper_bulb[lit=true,powered=false]");
        s.box(u + 1, 7, v, u + 1, 11, v, "light_gray_concrete");  // its fume duct
        // Two robots just after it.
        for (const int side : {-1, 1}) {
            const int ru = u + 7, rv = v + side * 3;
            s.set(ru, 1, rv, "gray_concrete");
            s.box(ru, 2, rv, ru, 4, rv, "orange_concrete");
            s.set(ru, 5, rv, "orange_concrete");
            s.set(ru, 5, rv - side, s.stair("orange_concrete", side > 0 ? Side::back : Side::front));
            s.set(ru, 5, rv - 2 * side, "orange_concrete_slab[type=bottom]");
            s.set(ru, 4, rv - 2 * side, "iron_bars");
            s.set(ru + 1, 1, rv, "yellow_concrete_slab[type=bottom]");
            s.set(ru - 1, 1, rv, "yellow_concrete_slab[type=bottom]");
        }
        // And someone's workbench.
        s.set(u + 11, 1, v + 4, "crafting_table");
        s.set(u + 12, 1, v + 4, s.facing("barrel", Side::front, "open=false"));
        s.set(u + 11, 2, v + 4, "lantern[hanging=false]");
    }
}

HallLook factory_look(Works& s) {
    World& w = s.world();
    HallLook look;
    switch (s.rng.pick(0, 2)) {
        case 0:
            look.wall = s.brick;
            look.base = w.mix({{"stone_bricks", 4}, {"cracked_stone_bricks", 1}});
            look.stripe = Mix(w.id("smooth_sandstone"));
            look.pier = "bricks";
            look.slab = "smooth_sandstone";
            look.roof = "polished_deepslate";
            break;
        case 1:
            look.wall = Mix(w.id("white_concrete"));
            look.base = Mix(w.id("polished_andesite"));
            look.stripe = Mix(w.id("cyan_concrete"));
            look.pier = "light_gray_concrete";
            look.slab = "smooth_stone";
            look.roof = "gray_concrete";
            break;
        default:
            look.wall = w.mix({{"yellow_terracotta", 1}, {"smooth_sandstone", 6}});
            look.base = Mix(w.id("mud_bricks"));
            look.stripe = Mix(w.id("green_terracotta"));
            look.pier = "mud_bricks";
            look.slab = "smooth_sandstone";
            look.roof = "brown_concrete";
            break;
    }
    look.window = "light_blue_stained_glass";
    look.floor = "smooth_stone";
    return look;
}

// Offices on two floors, with a stair, desks and lamps; the front door faces the front.
void offices(Works& s, const Hall& h, HallLook look) {
    look.bay = 5;
    look.floor = "birch_planks";
    s.hall(h, look);
    const int storeys = std::max(1, h.height / 5);
    for (int k = 1; k < storeys; ++k) {
        s.box(h.u0 + 1, k * 5, h.v0 + 1, h.u1 - 1, k * 5, h.v1 - 1, "smooth_stone_slab[type=top]");
        // Windows light every floor.
    }
    for (int k = 0; k < storeys; ++k) {
        const int y = k * 5;
        const Works floor(Frame(s.world(), s.frame().x(0, 0), s.frame().y() + y, s.frame().z(0, 0), s.frame().dir(Side::front)), s.length(), s.depth(), 1);
        for (int u = h.u0 + 4; u < h.u1 - 3; u += 5) {
            floor.desk(u, h.v0 + 4, Side::front);
            floor.set(u, 4, h.v0 + 4, "lantern[hanging=true]");
        }
        for (int u = h.u0 + 13; u < h.u1 - 2; ++u) {
            floor.box(u, 1, h.v1 - 1, u, 2, h.v1 - 1, u % 4 == 0 ? "smooth_quartz" : u % 4 == 1 ? "bookshelf" : "chiseled_bookshelf[facing=north,slot_0_occupied=false,slot_1_occupied=false,slot_2_occupied=false,slot_3_occupied=false,slot_4_occupied=false,slot_5_occupied=false]");
        }
        if (k > 0) {
            for (int u = h.u0 + 2; u < h.u1 - 2; ++u) {
                const int in = (u - h.u0) % look.bay;
                if (in > 1 && in < look.bay - 1 && y + 4 < h.height - 1) {
                    floor.box(u, 2, h.v0, u, 3, h.v0, look.window);
                }
            }
        }
    }
    for (int k = 0; k + 1 < storeys; ++k) {
        const bool right = k % 2 == 0;
        s.steps(right ? h.u0 + 3 : h.u0 + 9, h.v1 - 2, k * 5, right ? Side::right : Side::left, 5, 2, "birch");
    }
    s.door(h, Side::front, (h.u0 + h.u1) / 2, "spruce");
    s.clear((h.u0 + h.u1) / 2, 1, h.v0 + 1, (h.u0 + h.u1) / 2, 2, h.v0 + 5);
}

void crane_over(const Works& s, const Hall& h, int u, int hook) {
    for (const int v : {h.v0 + 1, h.v1 - 1}) {
        s.box(h.u0 + 1, h.height - 2, v, h.u1 - 1, h.height - 2, v, "gray_concrete");
    }
    s.box(u, h.height - 1, h.v0 + 1, u + 1, h.height - 1, h.v1 - 1, "yellow_concrete");
    s.box(u, h.height - 4, hook, u, h.height - 2, hook, "iron_chain[axis=y]");
    s.set(u, h.height - 5, hook, "iron_block");
}

}  // namespace

std::vector<Vec3> build_factory(World& world, const Site& site) {
    Works s = Works::on(world, site, Rng(site.seed).chance(0.5));
    const int L = s.length(), D = s.depth(), right = L - 180, back = D - 120;
    const BlockId grass = world.id("grass_block[snowy=false]");
    s.yard(8, 8, L - 9, D - 9, s.concrete);
    s.fence("andesite_wall", "iron_bars", 2);
    s.ring_road(2, 5);
    HallLook look = factory_look(s);

    // The hall, with three lines in it.
    const Hall hall{48, 44, 137 + right, 97 + back, 13, Roofing::saw_tooth};
    s.hall(hall, look);
    s.lights_under(hall, 9);
    const int product = s.rng.pick(0, 3);
    const int lines = 3, gap = (hall.v1 - hall.v0 - 14) / lines;
    for (int i = 0; i < lines; ++i) {
        production_line(s, hall.u0 + 8, hall.u1 - 24, hall.v0 + 14 + i * gap, product);
    }
    for (int i = 0; i <= lines; ++i) {
        const int v = hall.v0 + 7 + i * gap;
        if (v < hall.v1 - 2) {
            for (int u = hall.u0 + 2; u < hall.u1 - 1; ++u) {
                s.set(u, 0, v, "yellow_concrete");  // where it is safe to walk
            }
        }
    }
    for (int u = hall.u0 + 20; u < hall.u1 - 4; u += 20) {
        for (int i = 1; i < lines; ++i) {
            s.box(u, 1, hall.v0 + 8 + i * gap, u, hall.height, hall.v0 + 8 + i * gap, "light_gray_concrete");
        }
    }
    crane_over(s, hall, hall.u1 - 30, hall.v0 + 20);
    // Finished goods wait by the docks.
    for (int v = hall.v0 + 6; v < hall.v1 - 5; v += 8) {
        s.shelves(hall.u1 - 19, v, hall.u1 - 9, v + 1, 3);
    }
    s.forklift(hall.u1 - 5, hall.v0 + 12, Side::left);
    s.forklift(hall.u1 - 4, hall.v1 - 16, Side::right);
    // The foreman's room looks down on it all.
    s.box(hall.u0 + 1, 5, hall.v0 + 1, hall.u0 + 22, 5, hall.v0 + 5, "smooth_stone_slab[type=top]");
    s.box(hall.u0 + 1, 6, hall.v0 + 5, hall.u0 + 22, 6, hall.v0 + 5, "iron_bars");
    s.walls(hall.u0 + 4, 6, hall.v0 + 1, hall.u0 + 14, 9, hall.v0 + 4, "white_concrete");
    s.box(hall.u0 + 5, 7, hall.v0 + 4, hall.u0 + 13, 8, hall.v0 + 4, "light_blue_stained_glass_pane");
    s.box(hall.u0 + 4, 10, hall.v0 + 1, hall.u0 + 14, 10, hall.v0 + 4, "smooth_stone_slab[type=bottom]");
    s.clear(hall.u0 + 14, 6, hall.v0 + 3, hall.u0 + 14, 7, hall.v0 + 3);
    s.box(hall.u0 + 6, 6, hall.v0 + 2, hall.u0 + 9, 6, hall.v0 + 2, "smooth_quartz");
    s.set(hall.u0 + 7, 7, hall.v0 + 2, "potted_fern");
    s.set(hall.u0 + 10, 9, hall.v0 + 2, "lantern[hanging=true]");
    s.steps(hall.u0 + 27, hall.v0 + 3, 0, Side::left, 5, 2, "polished_andesite", false);

    // Docks: lorries back up to the gates on the right.
    s.yard(hall.u1 + 2, 40, L - 9, D - 9, s.asphalt);
    static constexpr std::array kLoads{Load::box, Load::box, Load::flat, Load::box};
    for (int i = 0; i < 4; ++i) {
        const int v = hall.v0 + 7 + i * (hall.v1 - hall.v0 - 10) / 4;
        s.gateway(hall, Side::right, v, 4, 5, i == 2);
        for (const int k : {-2, 5}) {
            s.box(hall.u1 + 3, 0, v + k, hall.u1 + 16, 0, v + k, "yellow_concrete");
        }
        if (i != 1) {
            s.lorry(hall.u1 + 16, v + 1, Side::right, kLoads[static_cast<std::size_t>(i)], paint(s.rng));
        }
    }
    s.lorry(L - 13, 43, Side::front, Load::box, paint(s.rng));

    // Silos and tanks on the left feed the hall through a rack of pipes.
    const Mix silver = world.mix({{"white_concrete", 5}, {"light_gray_concrete", 1}});
    const int high = std::min(s.rng.pick(20, 26), top_y - 12 - site.ground);
    for (int i = 0; i < 4; ++i) {
        const int cu = 16 + i % 2 * 13, cv = 74 + i / 2 * 14;
        s.silo(cu, cv, 4.4, high - i % 2 * 2, silver, look.pier);
        s.pipe({{cu + 1, high - 4, cv}, {cu + 1, high + 4, cv}, {41, high + 4, cv}, {41, 9, cv}, {47, 9, cv}}, "light_gray_concrete", false);
    }
    s.box(12, high + 3, 73, 34, high + 3, 75, "polished_deepslate_slab[type=top]");
    s.tank(17, 50, 7, 10, silver, "light_gray_concrete", "smooth_stone");
    s.tank(35, 57, 5, 13, Mix(world.id("light_gray_concrete")), "cyan_concrete", "smooth_stone");
    for (int i = 0; i < 3; ++i) {
        s.pipe({{23, 2 + i, 46 + i}, {44, 2 + i, 46 + i}, {44, 7 + i, 46 + i}, {47, 7 + i, 46 + i}}, i == 0 ? "green_concrete" : i == 1 ? "white_concrete" : "yellow_concrete", i == 0);
    }
    s.chimney(17, 31, 3.2, 1.9, std::min(44, top_y - 6 - site.ground), look.wall, look.pier == "bricks" ? "polished_granite" : "red_concrete");
    const Hall boiler{24, 25, 42, 37, 8, Roofing::gable};
    HallLook hut = look;
    hut.bay = 6;
    s.hall(boiler, hut);
    s.lights_under(boiler, 7);
    s.door(boiler, Side::right, 31);
    s.drum(27, 31, true, 10, 2, 4, Mix(world.id("waxed_exposed_copper")), "polished_deepslate");
    s.box(20, 6, 31, 24, 7, 31, "light_gray_concrete");

    // Offices at the front, then cars and lawns.
    const Hall front{50, 18, 88, 32, 15, Roofing::flat};
    HallLook tidy = look;
    offices(s, front, tidy);
    s.roof_plant(front.u0 + 2, front.v0 + 2, front.u1 - 2, front.v1 - 2, front.height + 2);
    s.box(66, 0, 33, 70, 0, 43, "smooth_stone");
    s.door(front, Side::back, 80, "spruce");
    s.door(hall, Side::front, 80);
    s.box(79, 5, 34, 81, 5, 42, "smooth_stone_slab[type=bottom]");
    for (const int v : {35, 41}) {
        s.box(79, 1, v, 79, 4, v, "andesite_wall");
        s.box(81, 1, v, 81, 4, v, "andesite_wall");
    }
    s.gateway(hall, Side::back, hall.u0 + 40, 5, 5);
    s.door(hall, Side::back, hall.u0 + 12);
    s.gateway(hall, Side::left, 84, 4, 5);
    s.yard(48, 8, 90, 16, Mix(grass));
    s.box(68, 0, 8, 70, 0, 16, "smooth_stone");
    s.yard(94, 10, 134 + right, 38, s.asphalt);
    for (const int row : {12, 28}) {
        for (int u = 97; u < 132 + right; u += 4) {
            s.box(u - 1, 0, row, u - 1, 0, row + 5, "white_concrete");
            if (s.rng.chance(0.75)) {
                s.car(u, row + 1, Side::front, paint(s.rng));
            }
        }
    }
    s.yard(138 + right, 10, L - 9, 38, Mix(grass));
    s.yard(10, 10, 44, 20, Mix(grass));
    // Behind: stacked containers, crates and pallets.
    for (int i = 0; i < 5; ++i) {
        const int u = 50 + i * 11;
        for (int k = 0; k < s.rng.pick(1, 2); ++k) {
            s.container(u, 1 + 3 * k, D - 17, true, paint(s.rng));
        }
        s.crate_stack(u + 2, D - 13);
    }
    for (int u = 20; u < L - 10; u += 24) {
        s.lamp(u, 8, Side::front, 6);
        s.lamp(u, D - 9, Side::back, 6);
    }
    for (int v = 24; v < D - 12; v += 24) {
        s.lamp(8, v, Side::left, 6);
        s.lamp(L - 9, v, Side::right, 6);
    }
    s.visit(hall.u0 + 4, 1, hall.v0 + 12);
    s.visit(hall.u1 - 4, 1, hall.v1 - 6);
    s.visit(hall.u0 + 18, 6, hall.v0 + 3);  // the foreman's gallery
    s.visit(hall.u0 + 12, 6, hall.v0 + 3);
    for (int y = 1; y < 15; y += 5) {
        s.visit(front.u0 + 12, y, front.v0 + 7);
    }
    s.visit(boiler.u1 - 2, 1, boiler.v0 + 3);
    s.open_gate(site, 3);
    s.trees(120);
    s.meadow();
    return s.visits;
}

std::vector<Vec3> build_warehouses(World& world, const Site& site) {
    Works s = Works::on(world, site, Rng(site.seed).chance(0.5));
    const int L = s.length(), D = s.depth(), right = L - 110;
    s.yard(1, 1, L - 2, D - 2, s.concrete);
    s.fence("andesite_wall", "iron_bars", 2);
    s.ring_road(2, 4);
    static constexpr std::array kTrims{"blue", "red", "green", "orange", "cyan"};
    const std::string trim(s.rng.of(kTrims));
    HallLook look;
    look.wall = world.mix({{"light_gray_concrete", 1}});
    look.base = Mix(world.id("polished_andesite"));
    look.stripe = Mix(world.id(trim + "_concrete"));
    look.pier = "white_concrete";
    look.slab = "smooth_stone";
    look.window = "light_blue_stained_glass";
    look.roof = "smooth_stone";
    const std::array halls{Hall{9, 9, 66, 33, 12, Roofing::gable}, Hall{9, D - 34, 66, D - 10, 12, Roofing::barrel}};
    s.yard(8, 34, 68, D - 35, s.asphalt);
    for (std::size_t i = 0; i < halls.size(); ++i) {
        const Hall& h = halls[i];
        s.hall(h, look);
        s.lights_under(h, 8);
        // Racks with aisles wide enough for a forklift.
        for (int v = h.v0 + 3; v < h.v1 - 3; v += 7) {
            for (const int u : {h.u0 + 4, h.u0 + 27}) {
                s.shelves(u, v, u + 19, v + 1, 3);
            }
        }
        const Side yard = i == 0 ? Side::back : Side::front;
        for (int k = 0; k < 5; ++k) {
            const int u = h.u0 + 5 + k * 11;
            s.gateway(h, yard, u, 4, 5, (k + static_cast<int>(i)) % 2 == 0 && k != 2);
            if ((k + static_cast<int>(i)) % 2 == 1) {
                s.lorry(u + 1, yard == Side::back ? h.v1 + 15 : h.v0 - 15, yard, s.rng.chance(0.75) ? Load::box : Load::flat, paint(s.rng));
            }
        }
        // Racks end short of the gates.
        const int lane = yard == Side::back ? h.v1 - 4 : h.v0 + 1;
        s.clear(h.u0 + 1, 1, lane, h.u1 - 1, 9, lane + 3);
        s.forklift(h.u0 + 25, h.v0 + 12, Side::front);
        s.forklift(h.u1 - 8, lane + 2, Side::left);
        for (int k = 0; k < 4; ++k) {
            s.crate_stack(h.u0 + 12 + 11 * k, yard == Side::back ? lane + 1 : lane + 1);
        }
        s.door(h, Side::right, (h.v0 + h.v1) / 2);
        s.desk(h.u1 - 4, h.v0 + 4, Side::front);
    }
    // Containers under a travelling crane.
    const int cu = 76 + right, crane = 14;
    s.yard(72, 8, L - 9, 46, s.asphalt);
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            const int high = s.rng.pick(0, 3);
            for (int y = 0; y < high; ++y) {
                s.container(cu + 2 + row * 7, 1 + 3 * y, 11 + k * 10, false, paint(s.rng));
            }
        }
    }
    const int cv = 11 + s.rng.pick(4, 22);
    for (const int u : {cu - 1, cu + 22}) {
        for (const int v : {cv, cv + 5}) {
            s.box(u, 1, v, u, crane, v, trim + "_concrete");
            s.set(u, 1, v, "polished_blackstone");
        }
        s.box(u, crane / 2, cv + 1, u, crane / 2, cv + 4, trim + "_concrete");
        s.box(u, 0, 9, u, 0, 42, "polished_deepslate");
    }
    for (const int v : {cv, cv + 5}) {
        s.box(cu - 3, crane + 1, v, cu + 24, crane + 1, v, trim + "_concrete");
        s.box(cu - 3, crane + 2, v, cu + 24, crane + 2, v, "iron_bars");
    }
    s.box(cu + 9, crane + 1, cv + 1, cu + 11, crane + 1, cv + 4, "gray_concrete");
    s.walls(cu + 12, crane - 2, cv + 1, cu + 14, crane, cv + 4, "light_blue_stained_glass");
    s.box(cu + 10, crane - 2, cv + 2, cu + 10, crane, cv + 2, "iron_chain[axis=y]");
    s.box(cu + 9, crane - 3, cv + 1, cu + 11, crane - 3, cv + 4, "yellow_concrete");
    // Offices, cars and a little green.
    const BlockId grass = world.id("grass_block[snowy=false]");
    s.yard(70, D - 38, L - 8, D - 8, Mix(grass));
    const Hall office{74 + right, D - 30, 98 + right, D - 17, 10, Roofing::flat};
    HallLook tidy = look;
    tidy.wall = Mix(world.id("white_concrete"));
    tidy.pier = "light_gray_concrete";
    offices(s, office, tidy);
    s.box(office.u0 + 11, 0, D - 38, office.u0 + 13, 0, D - 31, "smooth_stone");
    s.yard(70, D - 44, L - 8, D - 38, s.asphalt);
    for (int u = 74 + right; u < 100 + right; u += 4) {
        s.box(u - 1, 0, D - 43, u - 1, 0, D - 39, "white_concrete");
        if (s.rng.chance(0.7)) {
            s.car(u, D - 43, Side::front, paint(s.rng));
        }
    }
    for (const int u : {20, 44, 70, 92}) {
        s.lamp(u, 7, Side::front, 6);
        s.lamp(u, D - 8, Side::back, 6);
    }
    for (const Hall& h : halls) {
        s.visit(h.u0 + 2, 1, h.v0 + 9);
        s.visit(h.u1 - 2, 1, h.v1 - 9);
    }
    s.visit(office.u0 + 12, 1, office.v0 + 7);
    s.visit(office.u0 + 12, 6, office.v0 + 7);
    s.open_gate(site, 3);
    s.trees(60);
    s.meadow();
    return s.visits;
}

// ---------------------------------------------------------------------------------------------------- timber

namespace {

void log_stack(const Works& s, int u0, int v0, int size, int rows, std::string_view wood) {
    // Round timber lying along v, held by posts.
    for (int k = 0; k < rows; ++k) {
        const int from = k / 2, to = size - 1 - (k + 1) / 2;
        for (int i = from; i <= to; ++i) {
            for (int v = v0; v < v0 + 6; ++v) {
                s.set(u0 + i, 1 + k, v, s.along(wood, false));
            }
        }
    }
    for (const int u : {u0 - 1, u0 + size}) {
        for (const int v : {v0 + 1, v0 + 4}) {
            s.box(u, 1, v, u, rows, v, "spruce_fence");
        }
    }
}

void plank_stack(const Works& s, int u0, int v0, int size, int high, std::string_view wood) {
    // Sticks between the layers let the air through.
    for (int y = 1; y <= high; ++y) {
        for (int i = 0; i < size; ++i) {
            for (int b = 0; b < 2; ++b) {
                s.set(u0 + i, y, v0 + b, std::format("{}_{}", wood, y % 2 == 1 ? "planks" : "slab[type=top]"));
            }
        }
    }
}

}  // namespace

std::vector<Vec3> build_sawmill(World& world, const Site& site) {
    Rng pick(site.seed);
    Works s = Works::on(world, site, pick.chance(0.5));
    const int L = s.length(), D = s.depth();
    const Mix dirt = world.mix({{"coarse_dirt", 4}, {"packed_mud", 2}, {"gravel", 2}, {"podzol[snowy=false]", 1}});
    for (int v = 1; v < D - 1; ++v) {
        for (int u = 1; u < L - 1; ++u) {
            const double out = std::max(std::abs(u - L / 2.0) / (L / 2.0), std::abs(v - D / 2.0) / (D / 2.0));
            if (out < 0.88 + 0.12 * noise2(site.seed, u / 5.0, v / 5.0) || (std::min({u, v, L - 1 - u, D - 1 - v}) < 5 && std::min({u, v, L - 1 - u, D - 1 - v}) > 1)) {
                s.set(u, 0, v, dirt);
            }
        }
    }
    for (int i = 0; i < std::max(L, D); ++i) {
        for (const auto& [u, v] : {std::pair{i, 0}, std::pair{i, D - 1}, std::pair{0, i}, std::pair{L - 1, i}}) {
            if (u < L && v < D) {
                s.set(u, 1, v, i % 5 == 0 ? "spruce_log[axis=y]" : "spruce_fence");
            }
        }
    }
    static constexpr std::array kWoods{"spruce", "oak", "birch", "dark_oak"};
    const std::string wood(pick.of(kWoods)), other = wood == "spruce" ? "oak" : "spruce";

    // The saw hall: a timber frame, open at both ends, with logs going in and planks coming out.
    const int u0 = 9, u1 = 39, v0 = 33, v1 = 48, high = 7;
    s.box(u0, 0, v0, u1, 0, v1, "spruce_planks");
    for (int u = u0; u <= u1; u += 6) {
        for (const int v : {v0, v1}) {
            s.box(u, 1, v, u, high, v, s.frame().axis("spruce_log", Side::right).substr(0, 10) + "[axis=y]");
        }
        s.box(u, high, v0, u, high, v1, s.along("stripped_spruce_log", false));
        for (const int v : {v0 + 1, v1 - 1}) {
            s.set(u, high - 1, v, s.stair("spruce", v == v0 + 1 ? Side::front : Side::back, true));
        }
    }
    for (const int v : {v0, v1}) {
        for (int u = u0; u <= u1; ++u) {
            const int in = (u - u0) % 6;
            s.set(u, high, v, s.along("stripped_spruce_log", true));
            if (in == 0 || (v == v0 && in >= 1 && u > u0 + 12 && u < u0 + 18)) {
                continue;
            }
            // Boards below, a long opening above.
            s.box(u, 1, v, u, 3, v, in % 2 == 0 ? "spruce_planks" : "stripped_spruce_wood[axis=y]");
            s.set(u, 4, v, "spruce_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
            s.set(u, high - 1, v, in == 1 || in == 5 ? s.stair("spruce", in == 1 ? Side::left : Side::right, true) : "air");
        }
    }
    const int span = v1 - v0;
    for (int off = -2; off <= span + 2; ++off) {
        const int in = std::min(off, span - off), y = high + 1 + std::max(-1, in);
        const bool ridge = off == span / 2 || off == (span + 1) / 2;
        for (int u = u0 - 2; u <= u1 + 2; ++u) {
            const bool patch = unit_at(site.seed, u, off, 3) < 0.06;
            const std::string_view family = patch ? "oak" : "dark_oak";
            s.set(u, y, v0 + off, ridge ? std::string("dark_oak_planks") : s.stair(family, off < span / 2.0 ? Side::back : Side::front));
            if (ridge) {
                s.set(u, y + 1, v0 + off, "spruce_slab[type=bottom]");
            }
            if ((u == u0 || u == u1) && in > 0 && !ridge) {
                for (int k = high + 1; k < y; ++k) {
                    s.set(u, k, v0 + off, k % 3 == 0 ? "stripped_spruce_wood[axis=y]" : "spruce_planks");
                }
            }
        }
    }
    const int m = (v0 + v1) / 2;
    s.box(u0 - 6, 1, m, u1 + 5, 1, m, "polished_deepslate_slab[type=top]");
    for (int u = u0 - 6; u <= u1 + 5; ++u) {
        for (const int side : {-1, 1}) {
            s.set(u, 1, m + side, u % 3 == 0 ? "spruce_fence" : "spruce_slab[type=top]");
        }
    }
    s.box(u0 - 5, 2, m, u0 + 8, 2, m, s.along(wood + "_log", true));
    // The big blade in its guard.
    const int bu = u0 + 13;
    for (int a = -2; a <= 2; ++a) {
        for (int y = 0; y <= 3; ++y) {
            if (std::hypot(a, y) <= 2.6) {
                s.set(bu + a, 2 + y, m, "light_gray_stained_glass");
            }
        }
    }
    s.set(bu, 2, m, "iron_block");
    s.box(bu + 1, 1, m + 2, bu + 5, 2, m + 4, "green_concrete");
    s.set(bu + 5, 3, m + 3, "polished_blackstone_wall");
    s.set(bu + 1, 2, m + 2, s.facing("lever", Side::front, "face=wall,powered=false"));
    s.set(bu + 1, 2, m + 2, "yellow_concrete");
    s.box(bu + 5, 2, m, u1 + 4, 2, m, wood + "_slab[type=bottom]");
    s.set(bu + 14, 1, m + 5, s.facing("stonecutter", Side::front));
    s.set(bu + 12, 1, m + 5, s.facing("grindstone", Side::front, "face=floor"));
    s.set(bu + 10, 1, m + 5, "crafting_table");
    plank_stack(s, bu + 8, v0 + 2, 6, 3, wood);
    for (int u = u0 + 3; u < u1; u += 6) {
        s.set(u, high - 1, m, "lantern[hanging=true]");
        s.box(u, high, v0, u, high, v1, s.along("stripped_spruce_log", false));
    }

    // Timber waiting, by size and kind.
    int at = 9;
    for (int i = 0; at < 38; ++i) {
        const int size = pick.pick(4, 7);
        log_stack(s, at, 9, size, pick.pick(2, 4), (i % 2 == 0 ? wood : other) + "_log");
        if (pick.chance(0.8)) {
            log_stack(s, at, 19, size, pick.pick(2, 4), (i % 3 == 0 ? other : wood) + "_log");
        }
        at += size + 3;
    }
    s.lorry(12, 27, Side::left, Load::logs, paint(s.rng));

    // Two open sheds where planks dry.
    for (const int sv : {9, 22}) {
        const int a0 = 43, a1 = L - 8;
        for (int u = a0; u <= a1; u += (a1 - a0) / 2) {
            for (const int v : {sv, sv + 9}) {
                s.box(u, 1, v, u, 5, v, "spruce_log[axis=y]");
            }
        }
        for (int off = -1; off <= 10; ++off) {
            // One slope only, rising towards the back.
            const int halves = 11 + (off + 1) / 2;
            s.box(a0 - 1, halves / 2, sv + off, a1 + 1, halves / 2, sv + off, std::format("dark_oak_slab[type={}]", halves % 2 == 0 ? "bottom" : "top"));
        }
        for (int v = sv + 1; v < sv + 9; v += 3) {
            plank_stack(s, a0 + 1, v, a1 - a0 - 1, pick.pick(2, 4), v % 2 == 0 ? wood : other);
        }
        s.set(a0 + 4, 5, sv + 4, "lantern[hanging=true]");
    }
    // Sawdust blown out through a pipe.
    s.heap(47, 50, 6, 5, 5, world.mix({{"smooth_sandstone", 3}, {"sandstone", 1}, {"stripped_birch_wood[axis=y]", 1}}));
    s.pipe({{bu + 3, 3, m + 4}, {bu + 3, 5, m + 4}, {bu + 3, 5, v1 + 3}, {47, 5, v1 + 3}, {47, 7, v1 + 3}}, "waxed_oxidized_copper", true);
    // A hut for the foreman, with a stove.
    const int hu = 43, hv = 36;
    s.box(hu, 0, hv, hu + 8, 0, hv + 6, "spruce_planks");
    s.walls(hu, 1, hv, hu + 8, 4, hv + 6, "spruce_planks");
    for (const int u : {hu, hu + 8}) {
        for (const int v : {hv, hv + 6}) {
            s.box(u, 1, v, u, 4, v, "spruce_log[axis=y]");
        }
    }
    s.box(hu, 1, hv + 1, hu, 1, hv + 5, "cobblestone");
    s.box(hu + 8, 1, hv + 1, hu + 8, 1, hv + 5, "cobblestone");
    s.box(hu + 2, 2, hv, hu + 3, 3, hv, "glass_pane");
    s.box(hu + 8, 2, hv + 2, hu + 8, 3, hv + 4, "glass_pane");
    for (int off = -1; off <= 7; ++off) {
        const int in = std::min(off, 6 - off);
        s.box(hu - 1, 5 + in, hv + off, hu + 9, 5 + in, hv + off, in == 3 ? std::string("dark_oak_slab[type=bottom]") : s.stair("dark_oak", off < 3 ? Side::back : Side::front));
        for (int k = 5; k < 5 + in; ++k) {
            s.set(hu, k, hv + off, "spruce_planks");
            s.set(hu + 8, k, hv + off, "spruce_planks");
        }
    }
    for (const int half : {0, 1}) {
        s.set(hu + 6, 1 + half, hv, s.facing("spruce_door", Side::back, std::format("half={},hinge=left,open=false,powered=false", half == 0 ? "lower" : "upper")));
    }
    s.set(hu + 1, 1, hv + 5, s.facing("furnace", Side::front, "lit=false"));
    s.box(hu + 1, 2, hv + 5, hu + 1, 9, hv + 5, "cobblestone_wall");
    s.set(hu + 3, 1, hv + 5, s.facing("spruce_stairs", Side::back, "half=top"));
    s.set(hu + 4, 1, hv + 5, s.facing("spruce_stairs", Side::back, "half=top"));
    s.set(hu + 4, 1, hv + 4, s.facing("oak_stairs", Side::front, "half=bottom"));
    s.set(hu + 3, 2, hv + 5, "lantern[hanging=false]");
    s.set(hu + 7, 1, hv + 5, s.facing("barrel", Side::front, "open=false"));
    s.forklift(38, 30, Side::right);
    for (const auto& [u, v] : {std::pair{7, 7}, std::pair{40, 7}, std::pair{40, 30}, std::pair{7, D - 9}}) {
        s.box(u, 1, v, u, 4, v, "spruce_fence");
        s.set(u, 5, v, "lantern[hanging=false]");
    }
    const SiteGate gate = gate_of(site);
    const Dir side = turn(gate.out, 1);
    for (int k = -3; k <= 3; ++k) {
        const int x = gate.x + dx(side) * k, z = gate.z + dz(side) * k;
        const bool is_post = std::abs(k) == 3;
        for (int y = 1; y <= 5; ++y) {
            world.set(x, site.ground + y, z, is_post ? world.id("spruce_log[axis=y]") : y == 5 ? world.id(std::format("stripped_spruce_log[axis={}]", dx(side) != 0 ? "x" : "z")) : air);
        }
        if (!is_post) {
            world.set(x, site.ground, z, dirt.at(x, 0, z));
        }
    }
    s.visit(u0 + 2, 1, m + 4);
    s.visit(u1 - 3, 1, m - 4);
    s.visit(hu + 5, 1, hv + 2);
    s.trees(40);
    s.meadow();
    return s.visits;
}

}  // namespace industry
