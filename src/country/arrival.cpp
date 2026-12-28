#include "country/arrival.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

#include "city/plan.hpp"
#include "metro/layout.hpp"
#include "words/names.hpp"
#include "words/signs.hpp"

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
        int y = top_y - 1;
        while (y >= bottom_y && world.get(at_x, y, at_z) == air) {
            --y;
        }
        return y;
    };
    const auto stands_well = [&](int at_x, int at_z) -> std::optional<Vec3> {
        if (!world.inside(at_x - kElbowRoom, bottom_y, at_z - kElbowRoom) || !world.inside(at_x + kElbowRoom, bottom_y, at_z + kElbowRoom)) {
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

void welcome_visitors(World& world, const Atlas& atlas) {
    const auto arrival = arrival_in(world, atlas);
    if (!arrival) {
        return;
    }
    const Vec3 feet = arrival->feet;
    const int region_x = world.x0() / region_size, region_z = world.z0() / region_size;
    const std::string name = names::settlement(atlas, region_x, region_z);

    // What lies around, nearest first.
    struct Nearby {
        std::string text;
        double x, z;
        double away = 0;
    };
    std::vector<Nearby> sights;
    if (region_x == 0 && region_z == 0) {
        const CityPlan plan;
        sights = {{"Market", plan.market.x, plan.market.z},
                  {"Minster", (plan.cathedral.x0 + plan.cathedral.x1) / 2.0, (plan.cathedral.z0 + plan.cathedral.z1) / 2.0},
                  {"Castle", (plan.castle.x0 + plan.castle.x1) / 2.0, (plan.castle.z0 + plan.castle.z1) / 2.0},
                  {"Harbour", 256, 430}};
    }
    for (int x = region_x - 2; x <= region_x + 2; ++x) {
        for (int z = region_z - 2; z <= region_z + 2; ++z) {
            if (x == region_x && z == region_z) {
                continue;
            }
            const auto village = atlas.village(x, z);
            if (std::string town = names::settlement(atlas, x, z); !town.empty()) {
                sights.push_back({std::move(town), village ? village->x : (x + 0.5) * region_size, village ? village->z : (z + 0.5) * region_size});
            }
        }
    }
    for (Nearby& sight : sights) {
        sight.away = std::hypot(sight.x - feet.x, sight.z - feet.z);
    }
    std::ranges::stable_sort(sights, {}, &Nearby::away);

    // Where the people of a modern city walk.
    const auto city = atlas.city(region_x, region_z);
    const std::vector<metro::Pavement> walks = city ? metro::pavements(*city) : std::vector<metro::Pavement>{};
    const auto walked = [&](int x, int z) {
        constexpr double kElbow = 1.5;
        return std::ranges::any_of(walks, [&](const metro::Pavement& p) {
            const double px = x + 0.5, pz = z + 0.5;
            return px > std::min(p.x0, p.x1) - kElbow && px < std::max(p.x0, p.x1) + kElbow && pz > std::min(p.z0, p.z1) - kElbow && pz < std::max(p.z0, p.z1) + kElbow;
        });
    };

    // The board stands ahead and to one side, so that the view stays open, and beyond the free room round the arrival.
    constexpr std::array kAsides{40, -40, 60, -60, 85, -85, 110, -110, 140, -140};
    for (int away = 6; away <= 12; ++away) {
        for (const int aside : kAsides) {
            const double angle = (arrival->yaw + aside) * std::numbers::pi / 180;
            const int x = feet.x - static_cast<int>(std::lround(std::sin(angle) * away)), z = feet.z + static_cast<int>(std::lround(std::cos(angle) * away));
            const Dir faces = direction_to(x, z, feet.x, feet.z);
            constexpr std::array<std::string_view, 4> kArrows{"\u2191", "\u2192", "\u2193", "\u2190"};
            const auto notice = [&](const Nearby& to) {
                const int quarter = (static_cast<int>(direction_to(x, z, to.x, to.z)) - static_cast<int>(opposite(faces)) + 4) % 4;
                return Lines{std::string(kArrows[static_cast<std::size_t>(quarter)]), to.text, distance_text(to.away)};
            };
            std::vector<Lines> notices{{"Welcome to", name.empty() ? "the wilds" : name}};
            for (std::size_t i = 0; i < sights.size() && i < 5; ++i) {
                notices.push_back(notice(sights[i]));
            }
            // Not on a road, and not in a bed of flowers.
            const Dir along = turn(faces, 1);
            const auto paved = [&](int off) {
                const BlockId under = world.get(x + dx(along) * off, feet.y - 1, z + dz(along) * off);
                return under != air && is_footing(world.state(under)) && !walked(x + dx(along) * off, z + dz(along) * off) &&
                       !walked(x + dx(along) * off + dx(faces), z + dz(along) * off + dz(faces));
            };
            if (paved(-1) && paved(0) && paved(1) && notice_board(world, x, feet.y, z, faces, notices, 3, {"dark_oak", Dye::white, true})) {
                return;
            }
        }
    }
}
