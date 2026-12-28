// Builds one region of the invented world some way higher than it belongs, to measure what heights cost a server
// (scripts/heights.sh): height_cost X,Z HIGHER, where HIGHER is a multiple of 16.
#include <chrono>
#include <exception>
#include <print>
#include <string>
#include <string_view>

#include "app/numbers.hpp"
#include "app/region_build.hpp"
#include "country/region.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::println(stderr, "usage: height_cost X,Z HIGHER");
        return 2;
    }
    try {
        const auto at = read_numbers("a region", argv[1], 2, -1000, 1000);
        const int higher = read_number("HIGHER", argv[2], -2000, 2000);
        World low(at[0], at[1]);
        generate_region(low, Atlas(1), 1);
        World world(at[0], at[1], low.bottom() + higher, low.top() + higher);
        for (const std::string& state : low.palette().states()) {
            world.id(std::string_view(state).substr(std::string_view("minecraft:").size()));
        }
        for (int y = low.bottom(); y < low.top(); ++y) {
            for (int z = low.z0(); z < low.z0() + region_size; ++z) {
                for (int x = low.x0(); x < low.x0() + region_size; ++x) {
                    world.set(x, y + higher, z, low.get(x, y, z));
                }
            }
        }
        Bridge bridge;
        const BuildResult result = build_region(bridge, world, std::nullopt);
        std::println("{:.1f},{:.0f}", std::chrono::duration<double>(result.elapsed).count(), std::chrono::duration<double, std::milli>(result.slowest_tick).count());
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
        return 1;
    }
}
