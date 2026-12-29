// A region of the world comes back from the file exactly: blocks, heights, names and what the signs say.
#include "engine/adapter/replica.hpp"

#include <algorithm>
#include <filesystem>
#include <print>
#include <ranges>

#include "core/save.hpp"
#include "engine/tests/check.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

void check_same(const World& world, const Palette& palette, const Grid& grid) {
    CHECK(std::ranges::equal(palette.states(), world.palette().states()));
    CHECK(grid.origin_section() == world.grid().origin_section() && grid.sections() == world.grid().sections());
    const Vec3 count = grid.sections();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                CHECK(std::ranges::equal(grid.section(x, y, z), world.grid().section(x, y, z)));
            }
        }
    }
}

void round_trip(const World& world, engine::Jobs& jobs, const std::filesystem::path& path) {
    engine::save_region(path, replica::region_of(world, jobs));
    const replica::Restored back = replica::restore(engine::load_region(path));
    check_same(world, back.palette, back.grid);
    CHECK(back.extras == extras_of(world));

    // The older file of src/core keeps the blocks at these heights too, but not what is written on signs.
    save_grid(path, world.palette(), world.grid());
    const SavedGrid older = load_grid(path);
    check_same(world, older.palette, older.grid);
    std::filesystem::remove(path);
}

void bodies_meet_what_the_game_says() {
    const auto feel = [](const std::string& name) { return replica::feels_of(std::vector{"minecraft:" + name})[0]; };
    using enum engine::Feel;
    for (const char* const name : {"stone", "grass_block[snowy=false]", "warped_stem[axis=y]", "oak_fence_gate[open=false]", "snow[layers=3]", "azalea", "oak_leaves", "white_carpet", "glass"}) {
        CHECK(feel(name) == solid);
    }
    for (const char* const name : {"short_grass", "tall_grass[half=lower]", "oak_wall_sign[facing=north]", "oak_fence_gate[open=true]", "snow[layers=1]", "snow", "rail[shape=north_south]", "wall_torch[facing=east]"}) {
        CHECK(feel(name) == passable);
    }
    CHECK(feel("ladder[facing=north]") == climbable && feel("vine[north=true]") == climbable);
    CHECK(feel("water[level=0]") == liquid && feel("tall_seagrass[half=lower]") == liquid && feel("water_cauldron[level=3]") == solid);
}

}  // namespace

int main() {
    bodies_meet_what_the_game_says();
    engine::Jobs jobs;
    const auto path = std::filesystem::temp_directory_path() / "engine_replica_test.vox";
    {
        World world(-1, 2, -64, 2032);  // all heights the replica may use; 2032 is not a multiple of 32
        const int x = world.x0(), z = world.z0();
        world.box(x, -64, z, x + 511, -40, z + 511, world.id("stone"));
        world.set(x, 2031, z, world.id("glowstone"));
        world.set(x + 511, 2031, z + 511, world.id("dirt"));
        world.set(x + 40, 1000, z + 50, untouched);
        world.set(x + 3, 5, z + 4, world.id("oak_sign[rotation=4]"));
        world.write_on(x + 3, 5, z + 4, SignText{{{"Flinders Street", "Station", "", "caf\xc3\xa9"}, Dye::white, true}, {}});
        world.set(x + 9, 5, z + 4, world.id("white_banner[rotation=0]"));
        world.write_on(x + 9, 5, z + 4, BannerCloth{{{"stripe_top", Dye::red}, {"cross", Dye::blue}}});
        world.set(x + 300, -39, z + 400, world.id("lectern[facing=north]"));
        world.write_on(x + 300, -39, z + 400, Book{"A guide", "The city", {"First page\nand more", ""}});
        world.set(x + 301, -39, z + 400, world.id("oak_sign[rotation=0]"));  // nobody wrote on this one
        CHECK(extras_of(world).size() == 4);
        round_trip(world, jobs, path);
    }
    CHECK(throws<std::runtime_error>([] {
        engine::Region strange;
        strange.low = {0, 0, 0};
        strange.high = {16, 16, 10};
        replica::restore(strange);
    }));

    const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
    if (!std::filesystem::exists(tiles / "0_-1.bin")) {
        std::println("no map data here, so the true city was not tried");
        return 0;
    }
    const real::Tile tile = real::load_tile(tiles, 0, -1);  // the city beside Flinders Street Station
    const real::Span span = real::span_of(tile);
    World city(0, -1, span.bottom, span.top);
    real::build_real_region(city, tile, real::load_lines(tiles, 0, -1));
    CHECK(!extras_of(city).empty());
    round_trip(city, jobs, path);
}
