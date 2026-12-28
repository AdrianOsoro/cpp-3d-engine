#include "real/buildings.hpp"

#include <cmath>

namespace real {

int ground_y(const Tile& tile, int x, int z) { return kSea + static_cast<int>(std::floor(tile.height(x, z) + 0.5F)); }

void build_buildings(World&, const Tile&, std::vector<SignText>*) {}

}  // namespace real
