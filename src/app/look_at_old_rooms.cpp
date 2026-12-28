// Shows what is inside houses, twelve at a time: look_at_old_rooms FOLDER KIND SEED HEIGHT...
// KIND is a district (0..6, old houses), "villa" or "hotel"; every HEIGHT above the ground gives a plan and a cut-away view.
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <vector>

#include "building/house.hpp"
#include "building/style.hpp"
#include "core/connect.hpp"
#include "core/settle.hpp"
#include "metro/houses.hpp"
#include "metro/looks.hpp"
#include "metro/places.hpp"
#include "render/render.hpp"

int main(int argc, char** argv) {
    if (argc < 5) {
        std::println(stderr, "usage: look_at_old_rooms FOLDER KIND SEED HEIGHT...");
        return 2;
    }
    const std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    const std::string kind = argv[2];
    const int seed = std::atoi(argv[3]);
    constexpr int kGround = 80, kFirst = 40, kAcross = 4, kDown = 3;
    const int each = kind == "villa" ? 27 : 20;
    World world;
    world.box(20, kGround - 8, 20, 160, kGround, 140, world.id("grass_block[snowy=false]"));
    const metro::CityLooks looks = metro::looks_of(world, static_cast<Character>(seed % 4), Climate::mild);
    double mid_x = kFirst + each * kAcross / 2.0, mid_z = kFirst + each * kDown / 2.0, wide = each * kAcross, deep = each * kDown;
    if (kind == "hotel") {
        metro::build_hotel(metro::Kit(world, {kFirst, kFirst, kFirst + 63, kFirst + 39, Dir::north}, kGround, nullptr), looks, static_cast<std::uint64_t>(seed));
        wide = 66, deep = 42, mid_x = kFirst + 32, mid_z = kFirst + 20;
    } else {
        for (int n = 0; n < kAcross * kDown; ++n) {
            const int x = kFirst + n % kAcross * each, z = kFirst + n / kAcross * each;
            if (kind == "villa") {
                metro::build_villa(metro::Kit(world, {x, z, x + 13 + n % 4, z + 24, Dir::north}, kGround, nullptr, n % 2 == 1), looks.houses[static_cast<std::size_t>(n) % looks.houses.size()], static_cast<std::uint64_t>(seed + n));
                continue;
            }
            const auto district = static_cast<District>(std::atoi(kind.c_str()));
            const Lot lot{.x0 = x, .z0 = z, .x1 = x + 9 + n * 3 % 7, .z1 = z + 10 + n * 5 % 6, .y = kGround, .front = n % 3 == 0 ? Dir::west : Dir::north, .district = district};
            const std::vector<Style> styles = styles_for(world, district, lot.width(), lot.depth());
            Style style = styles[static_cast<std::size_t>(n + seed) % styles.size()];
            style.cellar = true;
            build_house(world, lot, style, Rng(static_cast<std::uint64_t>(seed * 100 + n)));
        }
    }
    settle_plants(world);
    connect_blocks(world);
    const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    for (int n = 4; n < argc; ++n) {
        const int height = std::atoi(argv[n]);
        View plan;
        plan.width = 1600;
        plan.height = static_cast<int>(1600 * deep / wide);
        plan.from = {mid_x, 280, mid_z};
        plan.to = {mid_x, 0, mid_z};
        plan.flat_width = wide;
        plan.cut_above = kGround + height;
        renderer.draw(plan, folder / std::format("plan{:+}.png", height));
        View slant = corner_view(1, {mid_x, kGround + height - 2.0, mid_z}, wide * 1.2);
        slant.width = 1600;
        slant.height = 1100;
        slant.cut_above = kGround + height;
        renderer.draw(slant, folder / std::format("cut{:+}.png", height));
    }
    return 0;
}
