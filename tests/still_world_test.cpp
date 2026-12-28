// The live game must leave finished regions alone: nothing in them may dry out or react to daylight.
#include <memory>
#include <print>
#include <string>

#include "check.hpp"
#include "country/region.hpp"

namespace {

constexpr int kSeed = 1;
constexpr int kWetReach = 4;  // farmland dries out further from water than this

int dry_farmland(const World& world) {
    int dry = 0;
    const auto& states = world.palette().states();
    const auto is = [&](int x, int y, int z, std::string_view name) {
        const BlockId id = world.get(x, y, z);
        return id < states.size() && states[id].starts_with(name);
    };
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = bottom_y; y < top_y; ++y) {
                if (!is(x, y, z, "minecraft:farmland")) {
                    continue;
                }
                bool wet = false;
                for (int dz = -kWetReach; dz <= kWetReach && !wet; ++dz) {
                    for (int dx = -kWetReach; dx <= kWetReach && !wet; ++dx) {
                        wet = is(x + dx, y, z + dz, "minecraft:water");
                    }
                }
                if (!wet && ++dry == 1) {
                    std::println("first dry farmland at {} {} {}", x, y, z);
                }
            }
        }
    }
    return dry;
}

void stays_as_built(int region_x, int region_z) {
    const Atlas atlas(kSeed);
    const auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, kSeed);
    const int dry = dry_farmland(*world);
    std::println("region {},{}: {} dry farmland", region_x, region_z, dry);
    CHECK(dry == 0);
    for (const std::string& state : world->palette().states()) {
        CHECK(!state.starts_with("minecraft:daylight_detector"));
    }
}

}  // namespace

int main() {
    stays_as_built(1, 0);
    stays_as_built(2, 0);
    stays_as_built(-3, -3);  // has narrow gardens
}
