// The private roads from big sites to the nearest public road. They are ordinary roads, so the land is shaped for them
// and nothing is built or planted on them.
#pragma once

#include <memory>
#include <span>
#include <vector>

#include "country/atlas.hpp"
#include "country/sites.hpp"

namespace industry {

// One drive for each site whose kind leaves its drive to this file. All lie within the region.
std::vector<std::shared_ptr<const Highway>> drives_of(const Atlas& atlas, std::span<const Site> sites);

}  // namespace industry
