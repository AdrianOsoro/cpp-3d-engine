// Writes TILES/airfields.txt from the open map alone, without making the tiles again: list_airfields MAP.osm.pbf TILES
#include <exception>
#include <print>

#include "real/airfields.hpp"

int main(int argc, char** argv) try {
    if (argc != 3) {
        std::println(stderr, "list_airfields MAP.osm.pbf TILES");
        return 2;
    }
    const std::size_t count = real::write_airfields(argv[1], argv[2]);
    std::println("{}: {} entries", real::airfields_file(argv[2]).string(), count);
} catch (const std::exception& problem) {
    std::println(stderr, "{}", problem.what());
    return 1;
}
