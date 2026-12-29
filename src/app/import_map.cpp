// Turns the files in data/ into tiles: import_map [x0 z0 x1 z1]. Without numbers it makes every region the map covers.
// Environment: OSM, TILES (files other than the usual), THREADS, WINDOW="south west north east" in degrees: only regions there.
// VICTORIA=1 takes them from the map of Australia instead, as far as the state's border. RING="from to" in kilometres makes
// only regions that far from the city's middle. KEEP=1 leaves tiles that are newer than the map file. It stops
// when less than ROOM gigabytes are free on the disk. LINES=1 writes only the files of fences, cliffs, dams and power lines.
// AIRFIELDS=1 writes only the lists of airfields and of racecourses, circuits and zoos, from the map of Australia or the one OSM
// names; an import of the whole of Victoria ends with them.
// LIST=file makes only the regions named in it, one in a line as 12_-7, and COAST=n those within n
// regions of the coast; given both, it makes both.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <print>
#include <sstream>
#include <string>

#include "real/airfields.hpp"
#include "real/import.hpp"
#include "real/racing_and_zoos.hpp"
#include "real/victoria.hpp"

namespace {

void write_lists(const real::ImportOptions& options) {
    std::println("{:9}  runways, taxiways, stands and helipads", real::write_airfields(options.osm, options.tiles));
    std::println("{:9}  racetracks, circuits and enclosures", real::write_grounds(options.osm, options.tiles));
}

}  // namespace

int main(int argc, char** argv) try {
    const std::filesystem::path data = std::filesystem::path(PROJECT_DIR) / "data";
    const auto setting = [](const char* name, const std::string& usual) {
        const char* value = std::getenv(name);
        return value ? std::string(value) : usual;
    };
    real::ImportOptions options;
    const bool victoria = setting("VICTORIA", "0") == "1";
    options.osm = setting("OSM", data / (victoria ? "osm/australia.osm.pbf" : "osm/melbourne.osm.pbf"));
    if (victoria) {
        options.round = real::around_victoria();
        options.state = "Victoria";
        options.window = {{{-39.95, 140.55}, {-33.7, 150.35}}};
    }
    options.keep = setting("KEEP", "0") == "1";
    options.near_coast = std::stoi(setting("COAST", "-1"));
    if (const std::string list = setting("LIST", ""); !list.empty()) {
        std::ifstream in(list);
        std::string name;
        for (int x = 0, z = 0; in >> name;) {
            if (std::sscanf(name.c_str(), "%d_%d", &x, &z) != 2) {
                throw std::runtime_error("LIST needs one region in each line, as 12_-7");
            }
            options.list.insert({x, z});
        }
        if (options.list.empty()) {
            throw std::runtime_error("no regions in " + list);
        }
    }
    options.only_nature = setting("NATURE", "0") == "1";
    options.only_lines = setting("LINES", "0") == "1";
    options.room_kept = std::stoull(setting("ROOM", "20")) << 30;
    if (const std::string ring = setting("RING", ""); !ring.empty()) {
        std::istringstream in(ring);
        if (!(in >> options.nearest >> options.furthest)) {
            throw std::runtime_error("RING needs two numbers");
        }
        options.nearest *= 1000, options.furthest *= 1000;
    }
    options.tiles = setting("TILES", data / "tiles");
    if (setting("AIRFIELDS", "0") == "1") {
        // Each list holds the whole state: made from the map of Melbourne it would lose most of it.
        if (!victoria && setting("OSM", "").empty()) {
            throw std::runtime_error("AIRFIELDS=1 needs VICTORIA=1 or OSM");
        }
        write_lists(options);
        return 0;
    }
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
    const bool whole = argc == 1 && setting("WINDOW", "").empty() && setting("RING", "").empty() && setting("LIST", "").empty() && setting("COAST", "").empty();
    if (victoria && whole && !options.only_lines) {
        write_lists(options);
    }
} catch (const std::exception& problem) {
    std::println(stderr, "{}", problem.what());
    return 1;
}
