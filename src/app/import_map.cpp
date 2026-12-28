// Turns the files in data/ into tiles: import_map [x0 z0 x1 z1]. Without numbers it makes every region the map covers.
// Environment: OSM, TILES (files other than the usual), THREADS, WINDOW="south west north east" in degrees for a map that
// holds more than is wanted.
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <print>
#include <sstream>
#include <string>

#include "real/import.hpp"

int main(int argc, char** argv) try {
    const std::filesystem::path data = std::filesystem::path(PROJECT_DIR) / "data";
    const auto setting = [](const char* name, const std::string& usual) {
        const char* value = std::getenv(name);
        return value ? std::string(value) : usual;
    };
    real::ImportOptions options;
    options.osm = setting("OSM", data / "osm/melbourne.osm.pbf");
    options.tiles = setting("TILES", data / "tiles");
    options.heights = data / "height";
    options.city = data / "city";
    options.threads = std::clamp(std::stoi(setting("THREADS", "6")), 1, 64);
    if (argc == 5) {
        options.regions = {std::stoi(argv[1]), std::stoi(argv[2]), std::stoi(argv[3]), std::stoi(argv[4])};
    } else if (argc != 1) {
        std::println(stderr, "usage: import_map [x0 z0 x1 z1]");
        return 2;
    }
    if (const std::string window = setting("WINDOW", ""); !window.empty()) {
        std::istringstream in(window);
        std::array<real::Degrees, 2> corners{};
        if (!(in >> corners[0].lat >> corners[0].lon >> corners[1].lat >> corners[1].lon)) {
            throw std::runtime_error("WINDOW needs four numbers");
        }
        options.window = corners;
    }
    const auto report = real::import_map(options, std::cout);
    for (const auto& [what, count] : report.count) {
        std::println("{:9}  {}", count, what);
    }
    for (const auto& problem : report.problems) {
        std::println("  {}", problem);
    }
} catch (const std::exception& problem) {
    std::println(stderr, "{}", problem.what());
    return 1;
}
