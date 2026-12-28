// Roads, lanes, footpaths and paths with their markings, on the ground, on bridges and in tunnels, and what stands beside them.
#pragma once

#include <optional>
#include <string_view>
#include <utility>

#include "real/ground.hpp"
#include "real/lanes.hpp"

namespace real {

// The surfaces of everything people and vehicles move on, on the ground.
void lay_streets(World& world, const Ground& ground);
// Decks with their parapets and piers, and tunnels with their walls.
void lay_bridges(World& world, const Ground& ground);
void lay_tunnels(World& world, const Ground& ground);
// Traffic lights, give-way signs, the names of the streets at their corners, lamps, benches, statues and the rest.
void furnish_streets(World& world, const Ground& ground);

// Whether something standing here would touch a car in the lane: a car is wider than the narrowest lanes.
bool brushes_cars(const Survey& survey, int x, int z);
// Whether someone may put a thing here; then `y` is where it stands, on a whole block.
bool stand_on(World& world, const Ground& ground, int x, int z, int& y);

// What the surface of one column looks like. `cover` says what lies here in this storey.
class Surfaces {
public:
    Surfaces(World& world, const Survey& survey);
    Paver at(const Storey& storey, Cover cover, int x, int z) const;

private:
    Paver road(const Course& course, const CrossSection& section, const Near& near) const;
    const Survey& s_;
    std::vector<CrossSection> sections_;
    Paver asphalt_, white_, kerb_, bluestone_kerb_, rail_, bed_, path_, sand_, dirt_, ballast_, sleeper_;
    std::vector<Paver> bluestone_, cobbles_, paving_;
};

}  // namespace real
