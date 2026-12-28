// Connection states, plants, random streams, and saving, on a few blocks each.
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/connect.hpp"
#include "core/noise.hpp"
#include "core/save.hpp"
#include "core/settle.hpp"
#include "core/world.hpp"

namespace {

std::string state_at(const World& world, int x, int y, int z) { return world.state(world.get(x, y, z)); }

void leaves_know_their_trunk() {
    World world;
    world.set(10, 80, 10, world.id("oak_log[axis=y]"));
    for (int i = 1; i <= 9; ++i) {
        world.set(10 + i, 80, 10, world.id("oak_leaves[persistent=true]"));
    }
    settle_plants(world);
    CHECK(state_at(world, 11, 80, 10) == "minecraft:oak_leaves[distance=1,persistent=true]");
    CHECK(state_at(world, 15, 80, 10) == "minecraft:oak_leaves[distance=5,persistent=true]");
    CHECK(state_at(world, 19, 80, 10) == "minecraft:oak_leaves[distance=7,persistent=true]");
}

void covered_grass_is_dirt() {
    World world;
    const BlockId grass = world.id("grass_block[snowy=false]");
    for (int x = 0; x < 5; ++x) {
        world.set(x, 80, 0, grass);
    }
    world.set(0, 81, 0, world.id("stone_bricks"));
    world.set(1, 81, 0, world.id("oak_slab[type=bottom]"));
    world.set(2, 81, 0, world.id("short_grass"));
    world.set(3, 81, 0, world.id("oak_fence"));
    settle_plants(world);
    CHECK(state_at(world, 0, 80, 0) == "minecraft:dirt");
    CHECK(state_at(world, 1, 80, 0) == "minecraft:dirt");
    CHECK(world.get(2, 80, 0) == grass);
    CHECK(world.get(3, 80, 0) == grass);
    CHECK(world.get(4, 80, 0) == grass);
}

void neighbours_connect() {
    World world;
    world.set(5, 80, 5, world.id("oak_fence"));
    world.set(6, 80, 5, world.id("oak_fence"));
    world.set(5, 80, 6, world.id("stone"));
    // Two roof edges that meet: the corner stair must turn.
    world.set(20, 80, 20, world.id("oak_stairs[facing=north,half=bottom]"));
    world.set(20, 80, 19, world.id("oak_stairs[facing=east,half=bottom]"));
    connect_blocks(world);
    CHECK(state_at(world, 5, 80, 5) == "minecraft:oak_fence[east=true,north=false,south=true,west=false]");
    CHECK(state_at(world, 20, 80, 20) == "minecraft:oak_stairs[facing=north,half=bottom,shape=outer_right]");
}

void streams_are_separate_and_repeat() {
    Rng a(stream_seed(1, "trees")), b(stream_seed(1, "trees")), other(stream_seed(1, "houses"));
    const auto first = a.bits();
    CHECK(first == b.bits());
    CHECK(first != other.bits());
    CHECK(noise2(7, 1.25, 3.5) == noise2(7, 1.25, 3.5));
    for (int i = 0; i < 1000; ++i) {
        const int n = a.pick(3, 5);
        CHECK(n >= 3 && n <= 5);
    }
}

void a_grid_survives_saving() {
    const auto file = std::filesystem::temp_directory_path() / "mc-world-save-test.grid";
    Palette palette;
    const BlockId stone = palette.add("minecraft:stone");
    Grid grid({2, 1, 1}, {-3, 4, 5});
    grid.at(0, 0, 0) = stone;
    grid.at(31, 15, 15) = untouched;
    SignText sign;
    sign.back = {{"to", "", "Fernwick", ""}, Dye::blue, true};
    const std::vector<PlacedExtra> extras{{{-40, 70, 80}, sign}, {{1, 2, 3}, BannerCloth{{{"cross", Dye::black}}}}, {{4, 5, 6}, Book{"Title", "Author", {"a page"}}}};
    save_grid(file, palette, grid, extras);
    const SavedGrid loaded = load_grid(file);
    CHECK(loaded.extras == extras);
    CHECK(loaded.palette.states().size() == 2 && loaded.palette.states()[1] == "minecraft:stone");
    CHECK(loaded.grid.origin_section() == grid.origin_section());
    for (int y = 0; y < 16; ++y) {
        for (int z = 0; z < 16; ++z) {
            for (int x = 0; x < 32; ++x) {
                CHECK(loaded.grid.at(x, y, z) == grid.at(x, y, z));
            }
        }
    }
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1);
    CHECK(throws<std::runtime_error>([&] { load_grid(file); }));
    std::filesystem::remove(file);
}

// Version 1 had no signs. Such files are the same up to the number of extras at the end.
void old_grid_files_can_still_be_read() {
    const auto file = std::filesystem::temp_directory_path() / "mc-world-old-save-test.grid";
    Palette palette;
    Grid grid({1, 1, 1}, {0, 4, 0});
    grid.at(3, 2, 1) = palette.add("minecraft:stone");
    save_grid(file, palette, grid);
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 4);
    CHECK(throws<std::runtime_error>([&] { load_grid(file); }));
    const auto set_version = [&](char version) {
        std::fstream stream(file, std::ios::binary | std::ios::in | std::ios::out);
        stream.seekp(4);
        stream.put(version);
    };
    set_version(1);
    const SavedGrid loaded = load_grid(file);
    CHECK(loaded.extras.empty() && loaded.grid.at(3, 2, 1) == grid.at(3, 2, 1));
    set_version(3);
    CHECK(throws<std::runtime_error>([&] { load_grid(file); }));
    std::filesystem::remove(file);
}

}  // namespace

int main() {
    leaves_know_their_trunk();
    covered_grass_is_dirt();
    neighbours_connect();
    streams_are_separate_and_repeat();
    a_grid_survives_saving();
    old_grid_files_can_still_be_read();
}
