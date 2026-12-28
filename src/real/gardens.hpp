// What gardeners add to the city's old parks: beds and hedges along the paths, the floral clock, rose and herb gardens, ferns
// in the gullies and lilies on the lakes. Paths, lawns, lakes and trees come from the map and are left as they are.
#pragma once

#include "real/ground.hpp"

namespace real::gardens {

// Call it when trees and furniture stand. It plants on grass only, never on a path.
void plant_gardens(World& world, const Ground& ground);

}  // namespace real::gardens
