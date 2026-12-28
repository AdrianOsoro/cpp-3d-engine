// Invented names for everything in the world. They depend only on the seed and the place, so whoever asks, from whichever
// region and in whatever order, gets the same answer. None is meant to be the name of a real place, person or company,
// except in the part of the world that is modelled on Victoria: see words/australia.hpp.
//
// `seed` is Atlas::seed() everywhere. Where there is no atlas, names::seed_of(world_seed) gives the same number.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/grid.hpp"

class Atlas;

namespace names {

std::uint64_t seed_of(std::uint64_t world_seed);

// At most kMostCityLetters letters, so that it fits on a gate in big letters. Never repeated within some thousand regions.
inline constexpr int kMostCityLetters = 9;
std::string city(std::uint64_t seed, int region_x, int region_z);
std::string village(std::uint64_t seed, int region_x, int region_z);
// The city or village of this region, or empty if nobody lives there.
std::string settlement(const Atlas& atlas, int region_x, int region_z);

// Land and water are named by areas of a few hundred blocks: the same wood or ridge keeps its name all over.
enum class Feature : std::uint8_t { river, lake, mountain, forest, valley, bay, beach, cape, island, moor };
std::string feature(std::uint64_t seed, Feature kind, int x, int z);

// Streets of a city, by their number from the west or north. No two in one city are alike.
std::string street(std::uint64_t seed, int region_x, int region_z, int number, bool runs_east);
// Lanes of an old town, by their number in its plan.
std::string lane(std::uint64_t seed, int number);
// Freeways have numbers: odd ones run north-south, even ones east-west, like the line of cities they join.
int freeway_number(int region_x, int region_z, bool runs_east);
std::string freeway(int region_x, int region_z, bool runs_east);  // "F12"

// People. A place has the same people each time.
std::string given_name(std::uint64_t seed);
std::string family_name(std::uint64_t seed);
std::string person(std::uint64_t seed);

// One number for a place, to pass to the functions below and to person().
std::uint64_t at(std::uint64_t seed, int x, int y, int z);

enum class Shop : std::uint8_t {
    bakery, books, tools, grocer, flowers, clothes, cafe, music, fish, toys, tea, lamps, maps, bicycles, pharmacy, pottery,
    // In the old towns and villages:
    smith, carpenter, tailor, brewer, herbs, candles, general,
    electronics, furniture
};
Shop any_modern_shop(std::uint64_t place);
std::string shop(std::uint64_t place, Shop kind);
// One word in capital letters for big lettering: "BREAD", "BOOKS".
std::string_view word_for(Shop kind);
std::string inn(std::uint64_t place);
std::string station(std::string_view town, std::uint64_t place);  // "Alderport Central"
// Other big places: "Fennelmere Airport" and the like are put together by whoever builds them, from a town's name.

}  // namespace names
