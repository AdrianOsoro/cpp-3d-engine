#include "app/source.hpp"

#include <format>
#include <stdexcept>

#include "country/region.hpp"
#include "real/arrival.hpp"
#if __has_include("real/region.hpp")
#include "real/region.hpp"
#include "real/span.hpp"
#define CAN_BUILD_VICTORIA 1
#endif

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
        .missing = [file](Source::Region r) { return std::filesystem::exists(file(r)) ? "" : "the map tile " + file(r).string(); },
        .make = [tiles]([[maybe_unused]] Source::Region r) -> std::unique_ptr<World> {
#ifdef CAN_BUILD_VICTORIA
            const real::Tile tile = real::load_tile(tiles, r.first, r.second);
            const real::Span span = real::span_of(tile);
            auto world = std::make_unique<World>(r.first, r.second, span.bottom, span.top);
            real::build_real_region(*world, tile);
            return world;
#else
            throw std::logic_error("this version of the program cannot build Victoria yet");
#endif
        },
        .kind = [](Source::Region) { return std::string("Victoria"); },
        .arrival = [](const World& world) { return real::arrival_in(world); },
        .home_x = real::kArrivalX,
        .home_z = real::kArrivalZ,
    };
}
