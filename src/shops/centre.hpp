// The big shopping centre: three levels of shops along a glass-roofed hall, with department stores at its ends,
// supermarkets, a food court and a cinema at its back, a car park of five decks beside it, and loading docks behind.
#pragma once

#include <vector>

#include "country/atlas.hpp"
#include "country/sites.hpp"
#include "shops/fittings.hpp"

namespace shops {

// What was built, for the tests and for whoever puts people and words there.
struct Report {
    std::vector<Spot> spots;      // places that people can walk to; "work: SHOP ..." and "queue: SHOP ..." are counters
    std::vector<Notice> notices;  // small signs that have no text in the world yet
};

void build_centre(World& world, const Atlas& atlas, const Site& site, Report* report = nullptr);

}  // namespace shops
