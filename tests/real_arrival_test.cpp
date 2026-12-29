// Where a player starts in the real Victoria, on a made-up tile and world round the crossing at Flinders Street Station.
#include "real/arrival.hpp"

#include <cmath>
#include <memory>

#include "check.hpp"
#include "real/span.hpp"

int main() {
    constexpr int kRegionX = 0, kRegionZ = -1, kGround = 9;
    real::Tile tile;
    tile.region_x = kRegionX, tile.region_z = kRegionZ;
    tile.land.assign(static_cast<std::size_t>(real::kTileSide) * real::kTileSide, kGround);
    // A street runs right over the place that is asked for.
    real::Way& street = tile.ways.emplace_back();
    street.kind = real::WayKind::primary;
    street.width = 14;
    street.points = {{-50, real::kArrivalZ}, {400, real::kArrivalZ}};
    const real::Span span = real::span_of(tile);
    const auto fresh = [&] {
        auto world = std::make_unique<World>(kRegionX, kRegionZ, span.bottom, span.top);
        world->box(world->x0(), span.bottom, world->z0(), world->x0() + region_size - 1, real::kSea + kGround, world->z0() + region_size - 1, world->id("stone"));
        return world;
    };
    const auto world = fresh();
    // On one side a roof hangs over everything, on the other lies water beside the kerb.
    world->box(0, real::kSea + kGround + 6, real::kArrivalZ - 60, 200, real::kSea + kGround + 6, real::kArrivalZ - 7, world->id("bricks"));
    world->box(0, real::kSea + kGround, real::kArrivalZ + 7, 200, real::kSea + kGround, real::kArrivalZ + 11, world->id("water[level=0]"));
    const auto arrival = real::arrival_in(*world, tile);
    CHECK(arrival.has_value());
    const Vec3 feet = arrival->feet;
    CHECK(feet.y == real::kSea + kGround + 1);
    CHECK(world->get(feet.x, feet.y, feet.z) == air && world->get(feet.x, feet.y - 1, feet.z) == world->id("stone"));
    CHECK(feet.z > real::kArrivalZ + 11 && feet.z < real::kArrivalZ + 16);
    CHECK(std::abs(feet.x - real::kArrivalX) <= 1);
    CHECK(arrival->yaw > 0 && arrival->yaw < 90);  // south-west

    // Nobody is sent into an empty world, nor to any other region.
    CHECK(!real::arrival_in(World(kRegionX, kRegionZ, span.bottom, span.top), tile));
    CHECK(!real::arrival_in(World(4, 4, span.bottom, span.top), tile));
}
