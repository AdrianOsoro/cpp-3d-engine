// Farms: crops that stay as they are, buildings one can walk into, and the same farms every time.
#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>

#include "check.hpp"
#include "country/farms.hpp"
#include "country/region.hpp"
#include "validate/validate.hpp"

namespace {

constexpr int kSeed = 1;
constexpr int kWetReach = 4;

struct Names {
    explicit Names(const World& world) : world_(world) {}
    std::string_view at(int x, int y, int z) const {
        std::string_view name = world_.state(world_.get(x, y, z));
        return name.substr(std::string_view("minecraft:").size());
    }
    const World& world_;
};

bool is_any(std::string_view state, std::initializer_list<std::string_view> names) {
    const std::string_view name = state.substr(0, state.find('['));
    return std::ranges::find(names, name) != names.end();
}

// Blocks that turn the farmland under them back into dirt.
bool is_solid(std::string_view s) {
    const std::string_view name = s.substr(0, s.find('['));
    return !(name == "air" || name.ends_with("carpet") || name.ends_with("grass") || name.ends_with("tulip") || name.ends_with("stem") || name.ends_with("bush") ||
             is_any(s, {"wheat", "carrots", "potatoes", "beetroots", "fern", "poppy", "dandelion", "cornflower", "allium", "water", "lantern", "oxeye_daisy", "blue_orchid", "azure_bluet", "lily_of_the_valley"}));
}

// Everything that could grow, dry out, fall or wash away in the live game. Returns how many places are wrong.
int unstable(const World& world, const Farms& farms) {
    // Only the farms' own land; roads and villages have their own tests.
    std::vector<bool> ours(static_cast<std::size_t>(region_size) * region_size);
    const auto claim = [&](int x0, int z0, int x1, int z1) {
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                ours[static_cast<std::size_t>((z - world.z0()) * region_size + x - world.x0())] = true;
            }
        }
    };
    for (const Farmstead& stead : farms.steads) {
        claim(stead.x0, stead.z0, stead.x1, stead.z1);
    }
    for (const FarmField& field : farms.fields) {
        claim(field.x0, field.z0, field.x1, field.z1);
    }
    const Names names(world);
    std::map<std::string, int> wrong;
    const auto report = [&](std::string_view what, int x, int y, int z) {
        if (++wrong[std::string(what)] <= 3) {
            std::println("  {} at {} {} {}: {} on {}", what, x, y, z, names.at(x, y, z), names.at(x, y - 1, z));
        }
    };
    const std::set<std::string> ripe{"wheat[age=7]", "carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "sweet_berry_bush[age=3]"};
    for (int z = world.z0() + 1; z < world.z0() + region_size - 1; ++z) {
        for (int x = world.x0() + 1; x < world.x0() + region_size - 1; ++x) {
            if (!ours[static_cast<std::size_t>((z - world.z0()) * region_size + x - world.x0())]) {
                continue;
            }
            for (int y = bottom_y + 1; y < top_y - 1; ++y) {
                if (world.get(x, y, z) == air) {
                    continue;
                }
                const std::string_view here = names.at(x, y, z), above = names.at(x, y + 1, z), below = names.at(x, y - 1, z);
                if (is_any(here, {"farmland"})) {
                    bool wet = false;
                    for (int b = -kWetReach; b <= kWetReach && !wet; ++b) {
                        for (int a = -kWetReach; a <= kWetReach && !wet; ++a) {
                            wet = names.at(x + a, y, z + b).starts_with("water[");
                        }
                    }
                    if (!wet) {
                        report("dry farmland", x, y, z);
                    }
                    if (is_solid(above)) {
                        report("smothered farmland", x, y + 1, z);
                    }
                } else if (is_any(here, {"wheat", "carrots", "potatoes", "beetroots", "sweet_berry_bush"})) {
                    if (!ripe.contains(std::string(here))) {
                        report("crop that still grows", x, y, z);
                    }
                    const bool bush = here.starts_with("sweet");
                    if (bush ? !is_any(below, {"coarse_dirt", "grass_block", "podzol", "dirt"}) : !below.starts_with("farmland")) {
                        report("crop on the wrong soil", x, y, z);
                    }
                    // The sky must be in sight nearby; that is always light enough by day.
                    bool light = false;
                    for (const auto& [a, b] : {std::pair{0, 0}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}, {4, 0}, {-4, 0}, {0, 4}, {0, -4}}) {
                        bool open = true;
                        for (int k = y + 1; k < std::min(y + 14, top_y) && open; ++k) {
                            const std::string_view s = world.inside(x + a, k, z + b) ? names.at(x + a, k, z + b) : "air";
                            open = s == "air" || s.contains("glass") || !is_solid(s) || s.contains("leaves");
                        }
                        light |= open;
                    }
                    if (!light && !bush) {  // bushes stay without light
                        report("crop in the dark", x, y, z);
                    }
                } else if (here.starts_with("water[") && !below.starts_with("water[")) {
                    if (below == "air") {
                        report("water over a hole", x, y, z);
                    }
                }
                if (here.starts_with("water[level=0")) {
                    for (const Dir d : all_dirs) {
                        const std::string_view side = names.at(x + dx(d), y, z + dz(d));
                        const bool weed = side.contains("seagrass") || side.starts_with("kelp");
                        if (!weed && !side.starts_with("water") && !is_solid(side)) {
                            report("water that would run", x, y, z);
                        }
                    }
                } else if (here.starts_with("sugar_cane") && !below.starts_with("sugar_cane")) {
                    const bool drinks = std::ranges::any_of(all_dirs, [&](Dir d) { return names.at(x + dx(d), y - 1, z + dz(d)).starts_with("water"); });
                    const std::string_view second = names.at(x, y + 1, z), third = names.at(x, y + 2, z);
                    const bool can_grow = second == "air" || (second.starts_with("sugar_cane") && third == "air");
                    if (!drinks || can_grow || names.at(x, y + 3, z).starts_with("sugar_cane")) {
                        report("cane that would break or grow", x, y, z);
                    }
                } else if (here.starts_with("pumpkin_stem") || here.starts_with("melon_stem")) {
                    report("stem that still grows", x, y, z);
                } else if (is_any(here, {"pumpkin", "melon", "hay_block", "short_grass", "fern", "short_dry_grass", "sunflower", "allium", "cornflower", "dandelion"}) && below == "air") {
                    report("nothing under it", x, y, z);
                }
                if (here.ends_with("_sapling") && !here.starts_with("potted")) {
                    report("sapling that would grow", x, y, z);
                }
            }
        }
    }
    int total = 0;
    for (const auto& [what, count] : wrong) {
        std::println("  {}: {}", what, count);
        total += count;
    }
    return total;
}

bool same(const Vec3& a, const Vec3& b) { return a == b; }

std::set<FarmKind> check_region(const Atlas& atlas, int region_x, int region_z, bool twice) {
    const auto started = std::chrono::steady_clock::now();
    const Farms farms = farms_in(atlas, region_x, region_z);
    const auto lone = std::chrono::steady_clock::now();
    const auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, kSeed);
    std::println("region {},{}: {} yards, {} fields, {} pastures, {} stalls, {} work places; farms alone {:.2f} s, whole region {:.2f} s", region_x, region_z, farms.steads.size(),
                 farms.fields.size(), farms.pastures.size(), farms.stalls.size(), farms.work.size(), std::chrono::duration<double>(lone - started).count(),
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - lone).count());
    for (const Farmstead& stead : farms.steads) {
        std::println("  {} {} {} to {} {}, y {}, front {}, road {} {}", name_of(stead.kind), stead.x0 - world->x0(), stead.z0 - world->z0(), stead.x1 - world->x0(), stead.z1 - world->z0(), stead.ground,
                     name_of(stead.front), stead.road.x - world->x0(), stead.road.z - world->z0());
    }
    std::map<std::string_view, int> crops;
    for (const FarmField& field : farms.fields) {
        ++crops[name_of(field.crop)];
    }
    for (const auto& [crop, count] : crops) {
        std::print("  {} {}", crop, count);
    }
    std::println("");

    CHECK(unstable(*world, farms) == 0);

    // On foot from each farm's end of the road into every one of its buildings.
    Walker walker(*world);
    for (const Farmstead& stead : farms.steads) {
        walker.explore_from(stead.road.x, stead.road.y, stead.road.z);
        CHECK(walker.reached(stead.gate.x, stead.gate.y, stead.gate.z));
    }
    int missed = 0;
    for (const FarmBuilding& building : farms.buildings) {
        if (!twice) {  // looking at one region by hand
            std::println("  {} at {} {} {}", building.name, building.inside.x - world->x0(), building.inside.y, building.inside.z - world->z0());
        }
        if (!walker.reached(building.inside.x, building.inside.y, building.inside.z)) {
            ++missed;
            std::println("  cannot reach the {} at {} {} {}", building.name, building.inside.x - world->x0(), building.inside.y, building.inside.z - world->z0());
        }
    }
    // Animals and workers have room where they are said to be.
    const Names names(*world);
    const auto roomy = [&](const Vec3& feet) {
        const std::string_view s = names.at(feet.x, feet.y, feet.z);
        return s == "air" || !is_solid(s) || s.contains("sunflower") || s.contains("slab") || s.contains("dry") || s.contains("snow[");
    };
    const auto check_place = [&](const Vec3& feet, std::string_view what, int number) {
        if (!roomy(feet) || names.at(feet.x, feet.y - 1, feet.z) == "air") {
            ++missed;
            std::println("  no room for {} {} at {} {} {}: {}", what, number, feet.x - world->x0(), feet.y, feet.z - world->z0(), names.at(feet.x, feet.y, feet.z));
        }
    };
    for (const Stall& stall : farms.stalls) {
        if (stall.kind != Beast::fish && stall.kind != Beast::bee) {
            check_place(stall.feet, "beast", static_cast<int>(stall.kind));
        }
    }
    for (const WorkPlace& place : farms.work) {
        check_place(place.feet, "work", static_cast<int>(place.work));
    }
    for (const FarmField& field : farms.fields) {
        for (const WorkPlace& place : field.work) {
            check_place(place.feet, "field work", static_cast<int>(field.crop));
        }
    }
    CHECK(missed == 0);

    // A pasture is closed: stepping from one of its places never leads to a crop.
    for (const Pasture& pasture : farms.pastures) {
        CHECK(!pasture.ground.empty());
        std::set<std::pair<int, int>> own;
        for (const Vec3& at : pasture.ground) {
            own.insert({at.x, at.z});
        }
        for (const Vec3& at : pasture.ground) {
            for (const Dir d : all_dirs) {
                const int x = at.x + dx(d), z = at.z + dz(d);
                if (!own.contains({x, z})) {
                    CHECK(!is_any(names.at(x, at.y - 1, z), {"farmland"}));
                }
            }
        }
    }

    if (twice) {
        const Atlas other(kSeed);
        const auto again = std::make_unique<World>(region_x, region_z);
        generate_region(*again, other, kSeed);
        for (int y = bottom_y; y < top_y; ++y) {
            for (int z = world->z0(); z < world->z0() + region_size; ++z) {
                for (int x = world->x0(); x < world->x0() + region_size; ++x) {
                    CHECK(world->get(x, y, z) == again->get(x, y, z));
                }
            }
        }
        const Farms repeat = farms_in(other, region_x, region_z);
        CHECK(repeat.work.size() == farms.work.size() && repeat.pastures.size() == farms.pastures.size());
        CHECK(std::ranges::equal(repeat.buildings, farms.buildings, same, &FarmBuilding::inside, &FarmBuilding::inside));
    }
    std::set<FarmKind> kinds;
    for (const Farmstead& stead : farms.steads) {
        kinds.insert(stead.kind);
    }
    return kinds;
}

}  // namespace

int main(int argc, char** argv) {
    const Atlas atlas(kSeed);
    if (argc == 3) {  // one region, by hand
        check_region(atlas, std::atoi(argv[1]), std::atoi(argv[2]), false);
        return 0;
    }
    CHECK(farms_in(atlas, 0, 0).steads.empty());
    // Melbourne's countryside has farms of its own.
    const Farms australian = farms_in(atlas, -3, 1);
    CHECK(australian.steads.empty() && australian.fields.empty());
    const auto mild = check_region(atlas, 4, 1, true);
    const auto dry = check_region(atlas, 3, 2, false);
    const auto cold = check_region(atlas, 0, -5, false);
    CHECK(mild.contains(FarmKind::mixed) && mild.contains(FarmKind::dairy));
    CHECK(dry.contains(FarmKind::finca));
    CHECK(cold.contains(FarmKind::northern));
}
