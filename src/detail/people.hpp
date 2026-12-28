// The last touch to a region: food stalls, terraces and stands on its open ground, and the posts of everyone who works,
// sells, sits or plays there (core/posts.hpp). It looks at the finished blocks, so it fits whatever was built.
#pragma once

#include "core/world.hpp"
#include "country/atlas.hpp"

struct CityPlan;

namespace jobs {

// Call after everything else has been built, before settle_plants() and connect_blocks().
void bring_people(World& world, const Atlas& atlas);
void bring_people_to_capital(World& world, const CityPlan& plan, std::uint64_t seed);

}  // namespace jobs
