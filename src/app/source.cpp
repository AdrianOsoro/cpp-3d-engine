#include "app/source.hpp"

#include <format>

#include "country/region.hpp"
#include "real/arrival.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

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
            real::build_real_region(*world, tile);
            return world;
        },
        .kind = [](Source::Region) { return std::string("Victoria"); },
        .arrival = [tiles](const World& world) {
            // Only one region has it, so its tile is simply read again.
            return world.inside(real::kArrivalX, world.bottom(), real::kArrivalZ)
                       ? real::arrival_in(world, real::load_tile(tiles, world.x0() / region_size, world.z0() / region_size))
                       : std::nullopt;
        },
        .home_x = real::kArrivalX,
        .home_z = real::kArrivalZ,
    };
}
