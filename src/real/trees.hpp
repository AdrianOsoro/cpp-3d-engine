#pragma once

#include <string_view>

#include "core/world.hpp"

namespace real {

// Grows the tree that this name stands for, botanical or common. `size` is its height in blocks; 0: unknown.
// No crown reaches further than 12 blocks from the trunk.
void grow_named(World& world, int x, int y, int z, std::string_view name, double size, Rng rng);

}  // namespace real
