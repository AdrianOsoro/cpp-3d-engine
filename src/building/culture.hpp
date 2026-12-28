// The building cultures of the endless world: what a village's houses are made of, how they are shaped, and how its
// plots are laid out. Every generator asks culture_at() once for a place and then builds with the answer.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "city/plan.hpp"
#include "core/noise.hpp"
#include "core/world.hpp"

class Atlas;

namespace culture {

enum class Culture : std::uint8_t {
    timber,    // the capital's own timber-framed houses, built by house.cpp
    log,       // snow country: log walls, steep roofs, carved gables
    coast,     // white cubes, blue doors and domes, roof terraces
    desert,    // mud brick round courtyards, wind towers, lattices
    canal,     // tall red brick with stepped gables and hoists
    slate,     // hill stone, slate roofs, end chimneys
    stilt,     // bamboo and thatch on posts, long verandas
    garden,    // paper and dark wood under curved roofs, with gardens
    hillside,  // bright plaster boxes stepping back in terraces
    prairie,   // boarded farm houses with porches, false fronts and red barns
    eco,       // wood, glass, planted roofs and solar panels
};
// All that build() knows; timber is not among them.
inline constexpr std::array kCultures{Culture::log, Culture::coast, Culture::desert, Culture::canal, Culture::slate,
                                      Culture::stilt, Culture::garden, Culture::hillside, Culture::prairie, Culture::eco};
std::string_view name_of(Culture culture);

enum class Role : std::uint8_t { hut, cottage, house, large_house, rich_house, inn, shop, workshop, hall };
inline constexpr std::array kRoles{Role::hut, Role::cottage, Role::house, Role::large_house, Role::rich_house, Role::inn, Role::shop, Role::workshop, Role::hall};
std::string_view name_of(Role role);

// The culture of a place. It changes over some three regions and always fits the climate and the shape of the land.
// All round Melbourne it is timber, which leaves the houses there as the other generators build them.
Culture culture_at(const Atlas& atlas, double x, double z);

struct Size {
    int width, depth;
};
// The size of plot this building wants, yard included.
Size lot_size(Culture culture, Role role, Rng& rng);
// An ordinary village's share of small and rich homes, with a shop or workshop now and then.
Role any_role(Rng& rng);

struct Room {
    int y;  // of the feet of whoever stands in it
    std::vector<std::pair<int, int>> cells;  // x, z
};
struct Built {
    int door_x = 0, door_y = 0, door_z = 0;  // the lower half of the front door
    std::vector<Room> rooms;
};
// Builds on a lot of any size from 9 by 9, furnished, with its yard. The land may be up to 4 blocks higher or lower than
// lot.y anywhere on the lot. Not for Culture::timber, which house.cpp builds.
Built build(World& world, const Lot& lot, Culture culture, Role role, std::uint64_t seed);

// What stands in the middle of a village: within 5 blocks of x, z, on level ground whose surface block is at y.
inline constexpr int kCentreReach = 5;
void build_centre(World& world, int x, int y, int z, Dir front, Culture culture, std::uint64_t seed);

// For what generators put between the houses.
struct Manners {
    std::string fence;        // round fields and gardens
    Mix path;                 // from door to road, and the village square
    std::string post, light;  // a street lamp: posts with a light on top
};
Manners manners_of(World& world, Culture culture);

}  // namespace culture
