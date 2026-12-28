// The country: the right landscape at known places, the same bush from both sides of a border, and nothing that the live game
// would change. Runs on maps made by hand, and on true tiles for those given: bush_test X,Z...
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "real/bush/bush.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

using namespace real;
using bush::Landscape;

namespace {

void places_have_their_landscape() {
    struct Known {
        std::string_view name;
        Degrees at;
        double height;
        Landscape landscape;
    };
    constexpr Known kKnown[]{{"Sherbrooke Forest", {-37.885, 145.36}, 400, Landscape::mountain_ash}, {"Maits Rest, Otways", {-38.755, 143.56}, 240, Landscape::mountain_ash}, {"Black Spur", {-37.59, 145.62}, 500, Landscape::mountain_ash},
                             {"Mount Hotham", {-36.976, 147.134}, 1850, Landscape::alpine}, {"Falls Creek", {-36.865, 147.28}, 1600, Landscape::snow_gum}, {"Mount Buller village", {-37.146, 146.45}, 1600, Landscape::snow_gum},
                             {"Barmah", {-35.95, 144.96}, 95, Landscape::red_gum}, {"Heathcote-Graytown", {-36.8, 144.6}, 220, Landscape::box_ironbark}, {"Sunset Country", {-34.8, 141.5}, 50, Landscape::mallee},
                             {"Rupanyup", {-36.63, 142.63}, 140, Landscape::wheat_plain}, {"Anglesea heath", {-38.40, 144.18}, 60, Landscape::coast_heath}, {"Port Campbell", {-38.62, 142.99}, 40, Landscape::coast_heath},
                             {"Skipton", {-37.7, 143.3}, 290, Landscape::volcanic_plain}, {"Plenty Gorge", {-37.65, 145.1}, 120, Landscape::grassy_woodland}};
    bool found = true;
    for (const Known& k : kKnown) {
        const Metres middle = Projection::to_blocks(k.at);
        // Landscapes mix at their edges, so most of the ground round the place counts.
        int right = 0, all = 0;
        for (int z = -400; z <= 400; z += 40) {
            for (int x = -400; x <= 400; x += 40) {
                right += bush::landscape_at(middle.x + x, middle.z + z, k.height) == k.landscape;
                ++all;
            }
        }
        if (right * 3 < all * 2) {
            std::println("{}: {} of {} columns are {}", k.name, right, all, bush::name_of(k.landscape));
            found = false;
        }
    }
    CHECK(found);
    CHECK(bush::rock_at(Projection::to_blocks({-39.03, 146.32}).x, Projection::to_blocks({-39.03, 146.32}).z) == bush::Rock::granite);
    CHECK(bush::rock_at(Projection::to_blocks({-38.665, 143.1}).x, Projection::to_blocks({-38.665, 143.1}).z) == bush::Rock::limestone);
}

std::unique_ptr<World> build(const Tile& tile) {
    const Span span = span_of(tile);
    auto world = std::make_unique<World>(tile.region_x, tile.region_z, span.bottom, span.top);
    build_real_region(*world, tile);
    return world;
}

// Hills with a creek's gully, all of it one wood, at this place of the true map.
Tile wood_at(Degrees at, int east, float height) {
    const Metres middle = Projection::to_blocks(at);
    Tile tile;
    tile.region_x = static_cast<int>(std::floor(middle.x / region_size)) + east;
    tile.region_z = static_cast<int>(std::floor(middle.z / region_size));
    const int x0 = tile.region_x * region_size - kMargin, z0 = tile.region_z * region_size - kMargin;
    for (int z = z0; z < z0 + kTileSide; ++z) {
        for (int x = x0; x < x0 + kTileSide; ++x) {
            tile.land.push_back(height + static_cast<float>(12 * std::sin(x / 60.0) + 9 * std::cos(z / 45.0)));
        }
    }
    Area wood;
    wood.id = 1;
    wood.kind = AreaKind::forest;
    const double x = middle.x, z = middle.z, far = 3000;
    wood.outline.outer = {{x - far, z - far}, {x + far, z - far}, {x + far, z + far}, {x - far, z + far}};
    tile.areas = {wood};
    return tile;
}

// What the game itself would change, or drop, as soon as someone comes near.
void stays_as_it_is(const World& world) {
    std::vector<BlockState> states;
    for (const std::string& text : world.palette().states()) {
        states.emplace_back(text);
    }
    static const std::set<std::string> kEarth{"grass_block", "dirt", "coarse_dirt", "podzol", "mud", "rooted_dirt", "moss_block", "farmland"};
    static const std::set<std::string> kNeedEarth{"short_grass", "fern", "tall_grass", "large_fern", "bush", "wildflowers"};
    static const std::set<std::string> kDry{"short_dry_grass", "tall_dry_grass", "dead_bush"};
    long wrong_ground = 0, loose = 0, fading = 0, dying = 0, growing = 0;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = world.bottom() + 1; y < world.top(); ++y) {
                const BlockId id = world.get(x, y, z);
                if (id == air) {
                    continue;
                }
                const BlockState &here = states[id], &under = states[world.get(x, y - 1, z)];
                const long before = wrong_ground;
                const bool upper = here.get("half", "lower") == "upper";
                if (kNeedEarth.contains(here.name) && !(upper ? under.name == here.name : kEarth.contains(under.name))) {
                    ++wrong_ground;
                }
                if (kDry.contains(here.name) && !kEarth.contains(under.name) && !under.ends_with("sand") && !under.ends_with("terracotta")) {
                    ++wrong_ground;
                }
                if (here.name == "wheat" && under.name != "farmland") {
                    ++wrong_ground;
                }
                if (wrong_ground > before && wrong_ground <= 5) {
                    std::println("{} on {} at {} {} {}", here.text(), under.text(), x, y, z);
                }
                loose += (here.name == "sand" || here.name == "red_sand" || here.name == "gravel") && world.get(x, y - 1, z) == air;
                fading += here.ends_with("_leaves") && here.get("persistent", "false") != "true";
                dying += here.name.ends_with("coral") || here.name == "ice" || (here.name == "kelp" && here.get("age", "0") != "25");
                growing += here.name == "kelp_plant" && states[world.get(x, y + 1, z)].name != "kelp_plant" && states[world.get(x, y + 1, z)].name != "kelp";
            }
        }
    }
    if (wrong_ground + loose + fading + dying + growing != 0) {
        std::println("region {},{}: {} plants on the wrong ground, {} loose sand, {} leaves that fade, {} that die or grow, {} open kelp", world.x0() / region_size, world.z0() / region_size, wrong_ground, loose, fading, dying, growing);
    }
    CHECK(wrong_ground == 0 && loose == 0 && fading == 0 && dying == 0 && growing == 0);
}

// Where the crowns of the western region end at the border, the eastern one goes on: as many leaves and as much wood touch it
// from either side, and nothing is cut off along it.
void borders_agree(Degrees at, float height) {
    const Tile west_tile = wood_at(at, 0, height), east_tile = wood_at(at, 1, height);
    const auto west = build(west_tile), east = build(east_tile);
    const auto again = build(west_tile);
    CHECK(std::ranges::equal(west->palette().states(), again->palette().states()));
    stays_as_it_is(*west);
    const int x = east->x0();
    const auto grown = [](const World& world, int px, int y, int z) {
        const std::string& state = world.state(world.get(px, y, z));
        return state.contains("_leaves") || state.contains("_wood");
    };
    long same = 0, all = 0, inside_same = 0, inside_all = 0;
    for (int z = west->z0(); z < west->z0() + region_size; ++z) {
        for (int y = west->bottom(); y < west->top(); ++y) {
            const bool a = grown(*west, x - 1, y, z), b = grown(*east, x, y, z), c = grown(*west, x - 2, y, z);
            all += a || b, same += a && b;
            inside_all += a || c, inside_same += a && c;
            CHECK(west->get(x - 1, y, z) == again->get(x - 1, y, z));
        }
    }
    std::println("at the border {} of {} go on, a block inside {} of {}", same, all, inside_same, inside_all);
    CHECK(all > 200 && std::abs(static_cast<double>(same) / static_cast<double>(all) - static_cast<double>(inside_same) / static_cast<double>(inside_all)) < 0.1);
}

}  // namespace

int main(int argc, char** argv) {
    places_have_their_landscape();
    borders_agree({-37.885, 145.36}, 400);
    borders_agree({-34.8, 141.5}, 60);
    const std::filesystem::path tiles = std::getenv("TILES") != nullptr ? std::getenv("TILES") : PROJECT_DIR "/data/tiles";
    for (int i = 1; i < argc; ++i) {
        const std::string_view text = argv[i];
        const auto comma = text.find(',');
        int x = 0, z = 0;
        std::from_chars(text.data(), text.data() + comma, x);
        std::from_chars(text.data() + comma + 1, text.data() + text.size(), z);
        stays_as_it_is(*build(load_tile(tiles, x, z)));
    }
    return 0;
}
