#include "country/arrival.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

#include "city/plan.hpp"

namespace {

constexpr int kFarthest = 240;     // from the wished place, before giving up
constexpr int kStreetHeight = 3;   // a surface further than this from the land is a roof, not a street
constexpr int kElbowRoom = 2;      // free blocks on every side

// What people walk on out of doors. Water, leaves and roofs of other materials are left out on purpose.
bool is_footing(std::string_view state) {
    static constexpr std::array<std::string_view, 17> kFooting{
        "grass_block", "dirt_path", "gravel", "coarse_dirt", "podzol", "sand", "snow_block", "stone", "smooth_stone", "stone_bricks",
        "cobblestone", "andesite", "polished_andesite", "light_gray_concrete", "polished_diorite", "mossy_cobblestone", "packed_mud"};
    state.remove_prefix(std::string_view("minecraft:").size());
    return std::ranges::contains(kFooting, state.substr(0, state.find('[')));
}

}  // namespace

std::optional<Arrival> arrival_in(const World& world, const Atlas& atlas) {
    const int region_x = world.x0() / region_size, region_z = world.z0() / region_size;
    const auto city = atlas.city(region_x, region_z);
    const bool capital = region_x == 0 && region_z == 0;
    // Where to stand if possible, and what to look at.
    double x = world.x0() + region_size / 2.0, z = world.z0() + region_size / 2.0, look_x = x, look_z = z;
    if (capital) {
        const CityPlan plan;
        const Point market = plan.market;
        look_x = market.x;
        look_z = market.z;
        // The top of the square, with the market, the cathedral and the castle all in sight.
        x = look_x + 12;
        z = look_z + 28;
    } else if (city) {
        // The corner of the central crossing, facing the plaza.
        x -= 13;
        z += 17;
        look_x -= 36;
        look_z += 36;
    } else if (const auto village = atlas.village(region_x, region_z)) {
        look_x = village->x;
        look_z = village->z;
        x = look_x + 18;
        z = look_z + 18;
    }

    std::vector<bool> footing;
    for (const std::string& state : world.palette().states()) {
        footing.push_back(is_footing(state));
    }
    const auto surface = [&](int at_x, int at_z) {
        int y = world.top() - 1;
        while (y >= world.bottom() && world.get(at_x, y, at_z) == air) {
            --y;
        }
        return y;
    };
    const auto stands_well = [&](int at_x, int at_z) -> std::optional<Vec3> {
        if (!world.inside(at_x - kElbowRoom, world.bottom(), at_z - kElbowRoom) || !world.inside(at_x + kElbowRoom, world.bottom(), at_z + kElbowRoom)) {
            return {};
        }
        const int y = surface(at_x, at_z);
        const BlockId under = world.get(at_x, y, at_z);
        if (y < sea_level || under >= footing.size() || !footing[under]) {
            return {};
        }
        // The capital shapes its own land, so its streets are not compared with the atlas.
        if (!capital && std::abs(y - atlas.ground(at_x + 0.5, at_z + 0.5)) > kStreetHeight) {
            return {};
        }
        for (int side_z = -kElbowRoom; side_z <= kElbowRoom; ++side_z) {
            for (int side_x = -kElbowRoom; side_x <= kElbowRoom; ++side_x) {
                if (surface(at_x + side_x, at_z + side_z) > y + 1) {
                    return {};
                }
            }
        }
        return Vec3{at_x, y + 1, at_z};
    };

    const int middle_x = static_cast<int>(x), middle_z = static_cast<int>(z);
    for (int ring = 0; ring <= kFarthest; ++ring) {
        for (int side_z = -ring; side_z <= ring; ++side_z) {
            for (int side_x = -ring; side_x <= ring; side_x += std::abs(side_z) == ring ? 1 : std::max(1, 2 * ring)) {
                if (const auto feet = stands_well(middle_x + side_x, middle_z + side_z)) {
                    const double yaw = std::atan2(-(look_x - feet->x), look_z - feet->z) * 180 / std::numbers::pi;
                    return Arrival{*feet, static_cast<int>(std::lround(yaw))};
                }
            }
        }
    }
    return {};
}
