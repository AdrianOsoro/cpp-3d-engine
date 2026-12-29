// Builds regions of the real Victoria and saves them for the engine: engine_export TILES FOLDER REGION_X,REGION_Z...
// Also compares the engine's file with the older one of src/core.
#include <algorithm>
#include <filesystem>
#include <format>
#include <print>

#include "core/save.hpp"
#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/tools/arguments.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

int main(int argc, char** argv) {
    if (argc < 4) {
        std::println(stderr, "engine_export TILES FOLDER REGION_X,REGION_Z...");
        return 2;
    }
    const std::filesystem::path folder = argv[2];
    std::filesystem::create_directories(folder);
    engine::Jobs jobs;
    for (int i = 3; i < argc; ++i) {
        const auto place = tools::numbers(argv[i]);
        const int rx = static_cast<int>(place.at(0)), rz = static_cast<int>(place.at(1));
        const real::Tile tile = real::load_tile(argv[1], rx, rz);
        const real::Span span = real::span_of(tile);
        World world(rx, rz, span.bottom, span.top);
        engine::Stopwatch watch;
        real::build_real_region(world, tile, real::load_lines(argv[1], rx, rz));
        std::println("region {},{}: y {} to {}, {} block states, generated in {:.1f} s", rx, rz, span.bottom, span.top, world.palette().states().size(), watch.seconds());

        const auto ours = folder / std::format("{}_{}.vox", rx, rz), older = folder / "older.mcwg";
        const auto megabytes = [](const auto& file) { return static_cast<double>(std::filesystem::file_size(file)) / 1e6; };
        const double old_save = tools::best_ms(3, [&] { save_grid(older, world.palette(), world.grid()); });
        const double old_load = tools::best_ms(3, [&] { load_grid(older); });
        std::println("  older file:  {:6.2f} MB, save {:6.1f} ms, load {:6.1f} ms, without the words on signs", megabytes(older), old_save, old_load);
        std::filesystem::remove(older);
        engine::Region region;
        const double pack = tools::best_ms(3, [&] { region = replica::region_of(world, jobs); });
        const double save = tools::best_ms(3, [&] { engine::save_region(ours, region); });
        const double load = tools::best_ms(3, [&] { engine::load_region(ours); });
        std::println("  engine file: {:6.2f} MB, save {:6.1f} ms (and {:.1f} to pack), load {:6.1f} ms, with {} notes", megabytes(ours), save, pack, load, region.notes.size());
    }
}
