// Connection states, plants, random streams, and saving, on a few blocks each.
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "check.hpp"
#include "core/connect.hpp"
#include "core/noise.hpp"
#include "core/save.hpp"
#include "core/settle.hpp"
#include "core/world.hpp"
#include "validate/validate.hpp"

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

// "stairs" contains "air", and the walker once took every stair for empty space.
void stairs_can_be_climbed() {
    World world;
    const BlockId stone = world.id("stone");
    world.box(0, 80, 0, 9, 80, 2, stone);
    for (int i = 0; i < 4; ++i) {
        world.set(2 + i, 81 + i, 1, world.id("oak_stairs[facing=east,half=bottom]"));
    }
    world.set(6, 84, 1, stone);
    Walker walker(world);
    walker.explore_from(0, 80, 1);
    CHECK(walker.reached(0, 81, 1));
    CHECK(!walker.reached(2, 81, 1));  // inside the first step
    CHECK(walker.reached(5, 85, 1));   // on top of the last
    CHECK(walker.reached(6, 85, 1));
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
    save_grid(file, palette, grid);
    const SavedGrid loaded = load_grid(file);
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

}  // namespace

int main() {
    leaves_know_their_trunk();
    covered_grass_is_dirt();
    neighbours_connect();
    stairs_can_be_climbed();
    streams_are_separate_and_repeat();
    a_grid_survives_saving();
}
