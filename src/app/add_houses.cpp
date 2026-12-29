// Adds the houses that the map does not have: add_houses [x0 z0 x1 z1], the first and last region; without them, all tiles.
// Environment: TILES (data/tiles), FOOTPRINTS (data/footprints), OUT (where the files go: TILES), THREADS (4).
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <format>
#include <print>
#include <string>

#include "real/houses.hpp"

int main(int argc, char** argv) try {
    const auto setting = [](const char* name, const std::string& otherwise) {
        const char* value = std::getenv(name);
        return value && *value ? std::string(value) : otherwise;
    };
    const std::filesystem::path tiles = setting("TILES", PROJECT_DIR "/data/tiles"), out = setting("OUT", tiles.string());
    std::vector<std::array<int, 2>> regions;
    if (argc == 5) {
        for (int z = std::stoi(argv[2]); z <= std::stoi(argv[4]); ++z) {
            for (int x = std::stoi(argv[1]); x <= std::stoi(argv[3]); ++x) {
                if (real::has_tile(tiles, x, z)) {
                    regions.push_back({x, z});
                }
            }
        }
    } else if (argc == 1) {
        for (const auto& entry : std::filesystem::directory_iterator(tiles)) {
            const std::string name = entry.path().filename().string();
            const auto line = name.find('_');
            int x = 0, z = 0;
            if (name.ends_with(".bin") && line != name.npos && std::from_chars(name.data(), name.data() + line, x).ec == std::errc{} && std::from_chars(name.data() + line + 1, name.data() + name.size(), z).ec == std::errc{}) {
                regions.push_back({x, z});
            }
        }
    } else {
        std::println(stderr, "add_houses [x0 z0 x1 z1]");
        return 2;
    }
    std::filesystem::create_directories(out);
    const auto start = std::chrono::steady_clock::now();
    for (const auto& [what, n] : real::add_houses(setting("FOOTPRINTS", PROJECT_DIR "/data/footprints"), tiles, out, regions, std::stoi(setting("THREADS", "4")))) {
        std::println("{:>10}  {}", n, what);
    }
    std::println("{} regions, {:.0f} s", regions.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
} catch (const std::exception& error) {
    std::println(stderr, "add_houses: {}", error.what());
    return 1;
}
