#include "app/source.hpp"

#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>

#include "country/region.hpp"
#include "real/arrival.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

// A word for what is in the file; "none" if there is no such file.
std::string content_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return "none";
    }
    std::uint64_t hash = 0xcbf29ce484222325;
    for (std::istreambuf_iterator<char> at(in), end; at != end; ++at) {
        hash = (hash ^ static_cast<unsigned char>(*at)) * 0x100000001b3;
    }
    return std::format("{:016x}", hash);
}

}  // namespace

Source invented_source(std::uint64_t seed) {
    const auto atlas = std::make_shared<const Atlas>(seed);
    return {
        .missing = [](Source::Region) { return std::string(); },
        .make = [atlas, seed](Source::Region r) {
            auto world = std::make_unique<World>(r.first, r.second);
            generate_region(*world, *atlas, seed);
            return world;
        },
        .kind = [atlas](Source::Region r) -> std::string {
            const auto site = atlas->city(r.first, r.second);
            return !site ? "countryside" : site->character == Character::old_town ? "the old capital" : "a modern city";
        },
        .arrival = [atlas](const World& world) { return arrival_in(world, *atlas); },
        .all = {},
        .version = [seed](Source::Region) { return std::format("seed-{}", seed); },
        .home_x = region_size / 2.0,
        .home_z = region_size / 2.0,
    };
}

Source victoria_source(const std::filesystem::path& tiles) {
    const auto file = [tiles](Source::Region r) { return tiles / std::format("{}_{}.bin", r.first, r.second); };
    return {
        .missing = [file, tiles](Source::Region r) { return real::has_tile(tiles, r.first, r.second) ? "" : "the map tile " + file(r).string(); },
        .make = [tiles](Source::Region r) -> std::unique_ptr<World> {
            const real::Tile tile = real::load_tile(tiles, r.first, r.second);
            const real::Span span = real::span_of(tile);
            auto world = std::make_unique<World>(r.first, r.second, span.bottom, span.top);
            real::build_real_region(*world, tile, real::load_lines(tiles, r.first, r.second));
            if (r == Source::Region{0, -1}) {  // measuring only: two closed rooms over a chunk's edge, a lamp in one
                const BlockId stone = world->id("stone"), lamp = world->id("glowstone");
                const int y = world->bottom() + 8;
                for (const int z : {-300, -268}) {
                    world->box(155, y - 1, z - 2, 164, y + 3, z + 2, stone);
                    world->box(156, y, z - 1, 163, y + 2, z + 1, air);
                }
                world->set(159, y, -300, lamp);
            }
            return world;
        },
        .kind = [](Source::Region) { return std::string("Victoria"); },
        .arrival = [tiles](const World& world) {
            // Only one region has it, so its tile is simply read again.
            return world.inside(real::kArrivalX, world.bottom(), real::kArrivalZ)
                       ? real::arrival_in(world, real::load_tile(tiles, world.x0() / region_size, world.z0() / region_size))
                       : std::nullopt;
        },
        .all = [tiles] {
            std::vector<Source::Region> found;
            std::error_code none;  // no folder: no tiles
            for (const auto& entry : std::filesystem::directory_iterator(tiles, none)) {
                const std::string name = entry.path().filename().string();
                int x = 0, z = 0, end = 0;
                if (std::sscanf(name.c_str(), "%d_%d.bin%n", &x, &z, &end) == 2 && end == static_cast<int>(name.size())) {
                    found.emplace_back(x, z);
                }
            }
            return found;
        },
        .version = [file](Source::Region r) {
            // Fences, walls and the like lie in a file of their own beside some tiles; it can also come later or go again.
            std::filesystem::path lines = file(r);
            lines.replace_extension(".lines");
            return std::format("tile-{}-lines-{}", content_of(file(r)), content_of(lines));
        },
        .home_x = real::kArrivalX,
        .home_z = real::kArrivalZ,
        .beside = true,
    };
}
