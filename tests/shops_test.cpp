// The big shopping centre: that it finds a place with every seed, that people can walk from the road to every shop in it,
// that every counter has somebody's place on both sides, and that no floor is dark.
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "country/region.hpp"
#include "shops/centre.hpp"
#include "shops/place.hpp"
#include "validate/validate.hpp"

using namespace shops;

namespace {

void there_is_always_room() {
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        const Atlas atlas(seed);
        const auto site = centre_site(atlas);
        CHECK(site.has_value());
        if (!site) {
            std::println("seed {}: no room for the shopping centre", seed);
            continue;
        }
        const double drive = std::hypot(std::max({site->x0 - site->road_x, site->road_x - site->x1, 0.0}), std::max({site->z0 - site->road_z, site->road_z - site->z1, 0.0}));
        std::println("seed {}: centre at {} {}, ground {}, {:.0f} blocks from the road at {:.0f}", seed, site->x0, site->z0, site->ground, drive, site->road_height);
        CHECK(std::abs(site->ground - site->road_height) < 0.25 * drive + 2);  // no steeper than a car can climb
        CHECK(site->x0 >= kCentreX * region_size && site->x1 < (kCentreX + 1) * region_size && site->z0 >= kCentreZ * region_size && site->z1 < (kCentreZ + 1) * region_size);
        for (const Footprint& f : atlas.built_up(kCentreX, kCentreZ)) {
            CHECK(f.x1 < site->x0 || f.x0 > site->x1 || f.z1 < site->z0 || f.z0 > site->z1);
        }
        CHECK(sites_in(atlas, kCentreX, kCentreZ).size() == 1);
    }
}

void goods_are_listed() {
    std::set<std::string_view> names;
    for (const Brand& b : all_brands()) {
        CHECK(!goods_of(b.trade).empty());
        CHECK(names.insert(b.name).second);
        CHECK(brand_of_post("work: " + std::string(b.name) + " checkout") == &b);
        for (const Good& good : goods_of(b.trade)) {
            CHECK(good.cents > 0 && !good.item.empty());
        }
    }
    CHECK(brand_of_post("work: somebody else") == nullptr);
}

int glow_of(const BlockState& state) {
    const std::string_view name = state.name;
    if (name == "sea_lantern" || name == "verdant_froglight" || name == "glowstone" || name == "shroomlight" || name == "beacon") {
        return 15;
    }
    return name == "lantern" ? 15 : name == "torch" || name == "end_rod" ? 14 : 0;
}

bool lets_light_through(const BlockState& state) {
    const std::string_view name = state.name;
    return name == "air" || name.contains("glass") || name.ends_with("_slab") || name.ends_with("_stairs") || name.ends_with("_carpet") || name.ends_with("_door") || name.ends_with("_fence") ||
           name.ends_with("_bars") || name.ends_with("_chain") || name.ends_with("_button") || name.contains("potted_") || name.contains("candle") || name.ends_with("_leaves") || name.ends_with("_bed") ||
           name == "cauldron" || name.ends_with("_plate") || name.ends_with("_skull") || name == "flower_pot" || name == "brewing_stand" || name == "water";
}

// Lamps only: at night there is no other light. Returns how many places where people walk inside are dark.
int dark_places(const World& world, const Walker& walker, const Site& site) {
    std::vector<int> glow;
    std::vector<bool> clear, leaves;
    for (const std::string& text : world.palette().states()) {
        const BlockState state(text);
        glow.push_back(glow_of(state));
        clear.push_back(lets_light_through(state));
        leaves.push_back(state.name.ends_with("_leaves") || state.name.ends_with("_log") || state.name.ends_with("_wood"));
    }
    const int width = site.width(), depth = site.depth(), low = site.ground, high = site.ground + 34;
    const auto index = [&](int x, int y, int z) { return static_cast<std::size_t>(((y - low) * depth + (z - site.z0)) * width + (x - site.x0)); };
    std::vector<int> light(static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) * static_cast<std::size_t>(high - low + 1));
    std::array<std::vector<Vec3>, 16> wave;
    for (int y = low; y <= high; ++y) {
        for (int z = site.z0; z <= site.z1; ++z) {
            for (int x = site.x0; x <= site.x1; ++x) {
                if (const int g = glow[world.get(x, y, z)]; g > 0) {
                    light[index(x, y, z)] = g;
                    wave[static_cast<std::size_t>(g)].push_back({x, y, z});
                }
            }
        }
    }
    for (int level = 15; level > 1; --level) {
        for (std::size_t n = 0; n < wave[static_cast<std::size_t>(level)].size(); ++n) {
            const Vec3 at = wave[static_cast<std::size_t>(level)][n];
            for (const Vec3 step : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
                const int x = at.x + step.x, y = at.y + step.y, z = at.z + step.z;
                if (x < site.x0 || x > site.x1 || z < site.z0 || z > site.z1 || y < low || y > high || !clear[world.get(x, y, z)] || light[index(x, y, z)] >= level - 1) {
                    continue;
                }
                light[index(x, y, z)] = level - 1;
                wave[static_cast<std::size_t>(level - 1)].push_back({x, y, z});
            }
        }
    }
    int dark = 0;
    for (int y = low + 1; y < low + 30; ++y) {
        for (int z = site.z0; z <= site.z1; ++z) {
            for (int x = site.x0; x <= site.x1; ++x) {
                bool roofed = false;  // a tree is no roof
                for (int h = y + 1; h <= high && !roofed; ++h) {
                    roofed = world.get(x, h, z) != air && !leaves[world.get(x, h, z)];
                }
                if (roofed && walker.reached(x, y, z) && light[index(x, y, z)] == 0 && ++dark % 25 == 1) {
                    std::println("dark at {} {} {}", x - site.x0, y - low, z - site.z0);
                }
            }
        }
    }
    return dark;
}

void everything_can_be_reached(std::uint64_t seed, const std::set<std::string>& known) {
    const Atlas atlas(seed);
    const auto site = centre_site(atlas);
    CHECK(site.has_value());
    if (!site) {
        return;
    }
    Report report;
    {
        const auto apart = std::make_unique<World>(kCentreX, kCentreZ);
        build_centre(*apart, atlas, *site, &report);
    }
    const auto world = std::make_unique<World>(kCentreX, kCentreZ);
    generate_region(*world, atlas, seed);
    for (const std::string& state : world->palette().states()) {
        const std::string name = BlockState(state).name;
        if (name != "air" && !known.contains(name)) {
            std::println("no such block: {}", name);
            CHECK(false);
        }
    }
    // From the public road where the drive leaves it.
    Walker walker(*world);
    const int x = static_cast<int>(std::floor(site->road_x)), z = static_cast<int>(std::floor(site->road_z));
    walker.explore_from(x, static_cast<int>(std::floor(site->road_height)) + 1, z);
    std::map<std::string, int> lost;
    int count = 0;
    for (const Spot& s : report.spots) {
        if (!walker.reached(s.x, s.y, s.z)) {
            ++count;
            if (++lost[s.name] <= 2) {
                std::println("cannot reach {} at {} {} {}", s.name, s.x - site->x0, s.y - site->ground, s.z - site->z0);
            }
        }
    }
    std::map<std::string, int> posts;
    for (const Spot& s : report.spots) {
        ++posts[s.name];
    }
    int tills = 0;
    for (const auto& [name, number] : posts) {
        if (name.starts_with("work: ")) {
            tills += number;
            CHECK(posts["queue: " + name.substr(6)] == number);
        }
    }
    const int dark = dark_places(*world, walker, *site);
    std::println("seed {}: {} places, {} out of reach, {} tills, {} dark", seed, report.spots.size(), count, tills, dark);
    CHECK(count == 0);
    CHECK(tills > 60);
    CHECK(dark == 0);
    for (const std::string_view shop : {"Coles", "Woolworths", "ALDI", "Kmart", "Target", "Big W", "Myer", "David Jones", "JB Hi-Fi"}) {
        CHECK(posts[std::string(shop) + " door"] > 0);
    }
    for (int wx = site->x0; wx <= site->x1; ++wx) {  // water that nothing holds would run in the live game
        for (int wz = site->z0; wz <= site->z1; ++wz) {
            for (int y = site->ground; y < site->ground + 40; ++y) {
                if (!world->state(world->get(wx, y, wz)).starts_with("minecraft:water")) {
                    continue;
                }
                for (const Vec3 step : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, -1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
                    CHECK(world->get(wx + step.x, y + step.y, wz + step.z) != air);
                }
            }
        }
    }
}

}  // namespace

int main() {
    std::set<std::string> known;
    std::ifstream colours(std::string(PROJECT_DIR) + "/config/block_colours.txt");
    for (std::string line; std::getline(colours, line);) {
        known.insert(line.substr(0, line.find(' ')));
    }
    goods_are_listed();
    there_is_always_room();
    everything_can_be_reached(1, known);
    everything_can_be_reached(5, known);
}
