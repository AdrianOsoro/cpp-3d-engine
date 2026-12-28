// Places for pets: kennels and hutches in gardens, a fenced dog park, a pet shop, a vet with a shelter, water bowls.
// The first half says where they are, as plain numbers that depend only on the site and the seed, so that src/life can
// put the animals there without looking at blocks. The second half builds them, each on a lot of its own.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "metro/kit.hpp"
#include "metro/layout.hpp"
#include "metro/looks.hpp"

namespace metro::pets {

enum class Kind : std::uint8_t {
    none,
    // In back gardens:
    dog, cat, rabbits, tortoise, parrot, fish,
    // For everyone:
    dog_park,
    // Animals that wait for a new home, in the shop and at the shelter:
    puppies, kittens, shop_rabbits, shop_parrots, shop_fish, shelter_dogs, shelter_cats
};
constexpr bool is_for_adoption(Kind kind) { return kind >= Kind::puppies; }

// Feet stand at y; yaw is the game's, 0 faces south.
struct Stand {
    double x = 0, y = 0, z = 0;
    float yaw = 0;
};

struct Place {
    Kind kind = Kind::none;
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0;  // where they may go, both ends included
    double y = 0;
    Stand bed;                           // kennel, window sill or perch; in a dog park the water bowl
    Stand door;                          // where they come from and go to
    std::uint64_t seed = 0;
};

// `seed` is Atlas::seed(), as for city_blocks().
std::vector<Place> places(const CitySite& site, std::uint64_t seed);

// What lives behind this house; about every second one has something.
Kind home_pet(const CityBlock& block, const HousePlot& house);

enum class Trade : std::uint8_t { none, shop, vet };
// Each city has one pet shop and one vet, on plots where houses would stand.
struct Trades {
    int shop_block = -1, vet_block = -1;  // index in city_blocks(); always the first plot of that block
};
Trades trades(const std::vector<CityBlock>& blocks);
Trade trade_of(const Trades& trades, const CityBlock& block, int house, const std::vector<CityBlock>& blocks);

// The part of a park block that is a dog park, if this park has one.
std::optional<Plot> dog_park_in(const CityBlock& park);

// ---- Building. h = 0 is the ground's top block. ----

// Kennel, hutch with a run, perch or fish pond in the corner of a back garden that begins at `first`, behind the house.
void build_home(const Kit& kit, Kind kind, int first);
// Any lot of at least 14 by 13: fence with a double gate at the front, benches, water, tunnel, jumps, ramp and slalom.
void build_dog_park(const Kit& kit, std::uint64_t seed);
// Lots of at least 14 by 20 with room for one car in front, as house_plots() gives.
void build_pet_shop(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_vet(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
// A bowl on the ground, for outside a cafe. Nothing happens where something stands already.
void water_bowl(const Kit& kit, int u, int v);

}  // namespace metro::pets
