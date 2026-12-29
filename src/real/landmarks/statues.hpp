// The statues, fountains, memorials and works of art that the map names, each at its true place with its name on a plaque.
//
// Public works from before about 1940 are shaped after the original as far as blocks allow: pose, horse, plinth, stone or
// bronze. Works that may still be under copyright are not copied: at their places stand simple figures of our own.
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "real/ground.hpp"

namespace real::statues {

enum class Origin : std::uint8_t {
    old_work,  // shaped after the original
    own,       // a figure of our own
    marker,    // the thing itself is flat, or a building that others make: a plaque on a low stone
};
enum class Footing : std::uint8_t { ground, water, bridge, roof };

struct Statue {
    std::int64_t id = 0;
    std::string name;            // as the plaque gives it; empty where the map has none, and then there is no plaque
    std::string figure;          // what was built, in words
    Origin origin = Origin::own;
    Footing footing = Footing::ground;
    Metres true_place;
    int x = 0, y = 0, z = 0;     // the middle; y is the first block above the ground
    int reach = 0;               // it stays within this many columns of the middle; the plaque hangs one further out
    bool narrow = false;         // there is only room for its plaque
    Dir out = Dir::south;        // the way it looks
    std::uint64_t seed = 0;
    std::string sort;
    SpotKind kind = SpotKind::statue;
};

// Finds the places. Depends only on the ground, so two neighbouring regions agree. Those that
// found no room on the ground have kNoRoom for y; raise_statues puts them on the roof of the building at their place.
inline constexpr int kNoRoom = -10000;
std::vector<Statue> place_statues(const Ground& ground);
// A plinth, a figure and a plaque, nothing else; what stood there gives way.
void draw_statue(World& world, const Statue& statue);
std::vector<std::pair<Vec3, std::string>> blocks_of(const Statue& statue);  // what draw_statue sets
// A work that is not built: the data has it twice, or, where `built_as` is empty, it was left out on purpose.
struct SecondEntry {
    std::int64_t id;
    std::string_view name, built_as, why;
};
std::span<const SecondEntry> second_entries();
std::string plain_name(std::string_view name);
std::string_view word_for(Origin origin);

// Places and builds them all, and marks their columns in the ground as built on, so that no tree, lamp or bench comes
// into them. Call it when the streets lie and before anything is planted.
std::vector<Statue> raise_statues(World& world, Ground& ground);
// The same ground with a ring round each of them, and the place before it, closed to trunks. For plant_trees only.
Ground ground_for_trees(const Ground& ground, const std::vector<Statue>& all);
// Cuts back the crowns that hide them. Call it when the trees stand.
void free_from_trees(World& world, const std::vector<Statue>& all);

}  // namespace real::statues
