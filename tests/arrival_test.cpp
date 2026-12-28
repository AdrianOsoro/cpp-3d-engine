// Logging in leads to a place where one can stand, out of doors, in every kind of region.
#include <memory>
#include <print>

#include "check.hpp"
#include "country/arrival.hpp"
#include "country/region.hpp"

int main() {
    constexpr int kSeed = 1;
    const Atlas atlas(kSeed);
    for (const auto& [x, z] : {std::pair{0, 0}, {2, 0}, {0, 2}, {1, 0}, {1, 1}, {-1, 0}}) {
        const auto world = std::make_unique<World>(x, z);
        generate_region(*world, atlas, kSeed);
        const auto arrival = arrival_in(*world, atlas);
        CHECK(arrival.has_value());
        if (!arrival) {
            continue;
        }
        const Vec3 at = arrival->feet;
        std::println("region {},{}: {} {} {} looking {}, on {}", x, z, at.x, at.y, at.z, arrival->yaw,
                     world->palette().states()[world->get(at.x, at.y - 1, at.z)]);
        CHECK(world->inside(at.x, at.y, at.z));
        CHECK(world->get(at.x, at.y - 1, at.z) != air);
        for (int y = at.y; y < top_y; ++y) {
            CHECK(world->get(at.x, y, at.z) == air);
        }
    }
}
