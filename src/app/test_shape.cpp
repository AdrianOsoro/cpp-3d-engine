// Stage 2 test: builds a 100x50x100 shape, then with --verify reads every block back and compares it.
#include <array>
#include <chrono>
#include <cmath>
#include <exception>
#include <print>
#include <string_view>
#include <thread>

#include "core/grid.hpp"
#include "core/palette.hpp"
#include "net/bridge.hpp"
#include "net/send_grid.hpp"

namespace {

constexpr Vec3 shape_size{100, 50, 100};
constexpr Vec3 origin_section{0, 4, 0};  // the block at 0 64 0

// A gyroid: one curved surface that fills the box with connected tunnels. It has blocks and air in every section and
// very few long runs, so it is a harder load than ordinary buildings.
void add_gyroid(Grid& grid, Palette& palette) {
    const std::array colours{
        palette.add("minecraft:blue_concrete"),  palette.add("minecraft:light_blue_concrete"),
        palette.add("minecraft:cyan_concrete"),  palette.add("minecraft:lime_concrete"),
        palette.add("minecraft:yellow_concrete"), palette.add("minecraft:orange_concrete"),
        palette.add("minecraft:red_concrete"),
    };
    const BlockId light = palette.add("minecraft:sea_lantern");
    constexpr double scale = 0.2;
    for (int y = 0; y < shape_size.y; ++y) {
        const BlockId colour = colours[static_cast<std::size_t>(y) * colours.size() / shape_size.y];
        for (int z = 0; z < shape_size.z; ++z) {
            for (int x = 0; x < shape_size.x; ++x) {
                const double a = x * scale;
                const double b = y * scale;
                const double c = z * scale;
                const double value = std::sin(a) * std::cos(b) + std::sin(b) * std::cos(c) + std::sin(c) * std::cos(a);
                if (std::abs(value) < 0.35) {
                    grid.at(x, y, z) = (x * 7 + y * 13 + z * 11) % 97 == 0 ? light : colour;
                }
            }
        }
    }
}

// Blocks that would drop, pop off or change shape if placing them triggered block updates.
void add_physics_samples(Grid& grid, Palette& palette) {
    const std::array samples{
        palette.add("minecraft:sand"),
        palette.add("minecraft:gravel"),
        palette.add("minecraft:wall_torch[facing=north]"),
        palette.add("minecraft:oak_door[facing=east,half=lower,hinge=left,open=false,powered=false]"),
        palette.add("minecraft:oak_stairs[facing=north,half=bottom,shape=inner_left,waterlogged=false]"),
        palette.add("minecraft:oak_fence[east=true,north=false,south=false,waterlogged=false,west=true]"),
    };
    for (std::size_t i = 0; i < samples.size(); ++i) {
        grid.at(2 + 3 * static_cast<int>(i), 54, 2) = samples[i];
    }
}

}  // namespace

int main(int argc, char** argv) {
    const bool verify = argc == 2 && std::string_view(argv[1]) == "--verify";
    if (argc > 1 && !verify) {
        std::println(stderr, "usage: test_shape [--verify]");
        return 2;
    }
    try {
        using Clock = std::chrono::steady_clock;
        using Milliseconds = std::chrono::duration<double, std::milli>;

        const auto start = Clock::now();
        Palette palette;
        Grid grid({7, 4, 7}, origin_section);
        add_gyroid(grid, palette);
        add_physics_samples(grid, palette);
        std::println("generated in {:.1f} ms", Milliseconds(Clock::now() - start).count());

        Bridge bridge;
        bridge.on_progress = [](const Progress& progress) {
            std::println("  {} blocks placed, {} batches waiting", progress.blocks_placed, progress.batches_waiting);
        };
        const BuildResult result = send_grid(bridge, palette, grid, EmptySections::clear);
        std::println("placed {} blocks in {:.2f} s; slowest server tick {:.1f} ms", result.blocks_placed,
                     std::chrono::duration<double>(result.elapsed).count(), Milliseconds(result.slowest_tick).count());

        if (verify) {
            // Falling blocks and pop-offs happen a few ticks later, so give them time to go wrong.
            std::this_thread::sleep_for(std::chrono::seconds(2));
            const std::size_t differences = count_differences(bridge, palette, grid);
            std::println("read the area back: {} differences", differences);
            return differences == 0 ? 0 : 1;
        }
        return 0;
    } catch (const RequestError& error) {
        std::println(stderr, "refused (error {}): {}", error.code, error.what());
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
    }
    return 1;
}
