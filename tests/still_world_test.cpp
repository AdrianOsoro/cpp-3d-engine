// The live game must leave finished regions alone: nothing in them may dry out or react to daylight.
#include <algorithm>
#include <array>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <utility>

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

// One layer of snow lets grass live; more kill it, and so do full blocks.
bool buries_grass(std::string_view above) {
    return (above.starts_with("minecraft:snow[") && !above.contains("layers=1]")) || above == "minecraft:snow_block" || above.contains("basalt");
}

bool will_rust(std::string_view block) {
    return (block.contains("copper") || block.contains("lightning_rod")) && !block.starts_with("minecraft:waxed_") && !block.contains("copper_ore") &&
           !block.contains("raw_copper") && !block.contains("copper_torch") && !block.contains("copper_wall_torch");
}

// Plants that would still grow, cane without water, grass that no light reaches, and copper without wax.
int unsettled(const World& world) {
    static constexpr std::array kSeedlings{"minecraft:wheat[", "minecraft:carrots[", "minecraft:potatoes[", "minecraft:beetroots["};
    int found = 0;
    const auto& states = world.palette().states();
    const auto at = [&](int x, int y, int z) -> std::string_view {
        const BlockId id = world.get(x, y, z);
        return id < states.size() ? std::string_view(states[id]) : "";
    };
    const auto report = [&](std::string_view what, int x, int y, int z) {
        if (++found <= 5) {
            std::println("{} at {} {} {}", what, x, y, z);
        }
    };
    for (int z = world.z0() + 1; z < world.z0() + region_size - 1; ++z) {
        for (int x = world.x0() + 1; x < world.x0() + region_size - 1; ++x) {
            for (int y = bottom_y + 1; y < top_y - 3; ++y) {
                const std::string_view here = at(x, y, z), above = at(x, y + 1, z), below = at(x, y - 1, z);
                if (std::ranges::any_of(kSeedlings, [&](std::string_view name) { return here.starts_with(name); })) {
                    const bool ripe = here.contains("age=7") || (here.starts_with("minecraft:beetroots") && here.contains("age=3"));
                    if (!ripe) {
                        report("a crop that still grows", x, y, z);
                    }
                } else if (here.starts_with("minecraft:sugar_cane") && !below.starts_with("minecraft:sugar_cane")) {
                    constexpr int kFullHeight = 3;
                    int tall = 1;
                    while (at(x, y + tall, z).starts_with("minecraft:sugar_cane")) {
                        ++tall;
                    }
                    if (tall < kFullHeight && at(x, y + tall, z) == "minecraft:air") {
                        report("cane that still grows", x, y, z);
                    }
                    bool wet = false;
                    for (const auto& [dx, dz] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                        const std::string_view beside = at(x + dx, y - 1, z + dz);
                        wet = wet || beside.starts_with("minecraft:water") || beside.contains("waterlogged=true");
                    }
                    if (!wet || below.starts_with("minecraft:dirt_path")) {
                        report("cane that cannot stand", x, y, z);
                    }
                } else if (here.starts_with("minecraft:grass_block") && above.contains("sandstone") && !above.contains("_wall") && !above.contains("slab") && !above.contains("stairs")) {
                    report("grass under stone", x, y, z);
                } else if (here.starts_with("minecraft:grass_block") && buries_grass(above)) {
                    report("grass that is buried", x, y, z);
                } else if (here.starts_with("minecraft:cactus[") && above == "minecraft:air") {
                    // Read from the game: with nothing on top it ages and grows, unless it is full grown and at least three high.
                    if (!here.contains("age=15") || !below.starts_with("minecraft:cactus[") || !at(x, y - 2, z).starts_with("minecraft:cactus[")) {
                        report("a cactus that still grows", x, y, z);
                    }
                } else if (will_rust(here)) {
                    report("copper that rusts", x, y, z);
                }
            }
        }
    }
    return found;
}

void stays_as_built(int region_x, int region_z) {
    const Atlas atlas(kSeed);
    const auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, kSeed);
    const int dry = dry_farmland(*world);
    std::println("region {},{}: {} dry farmland", region_x, region_z, dry);
    CHECK(dry == 0);
    const int growing = unsettled(*world);
    std::println("region {},{}: {} blocks that would change", region_x, region_z, growing);
    CHECK(growing == 0);
    for (const std::string& state : world->palette().states()) {
        CHECK(!state.starts_with("minecraft:daylight_detector"));
    }
}

}  // namespace

int main() {
    stays_as_built(1, 0);
    stays_as_built(2, 0);
    stays_as_built(-2, 0);
    stays_as_built(-3, -3);  // has narrow gardens
    stays_as_built(3, 2);    // a desert with farms
}
