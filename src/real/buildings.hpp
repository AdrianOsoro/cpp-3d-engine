// Everything that is built rather than laid out: houses, towers, shops, landmarks, statues. All of it comes from a tile.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/world.hpp"
#include "real/tile.hpp"

namespace real {

namespace built {
class Field;  // whose ground is where; for mend_shop_signs
}

// Words for a sign that already stands at (x, y, z). The block is there without its text, which blocks cannot carry.
struct SignText {
    int x, y, z;
    std::string text;  // lines are parted by '\n', at most four
};

// Call it after land and streets, and before connect_blocks and settle_plants. It never reads the world, so that
// neighbouring regions agree: a building stands on the ground that ground_y gives.
std::shared_ptr<const built::Field> build_buildings(World& world, const Tile& tile, std::vector<SignText>* signs = nullptr);

// The highest block of the bare land; people stand on the one above. Buildings and the streets before them must agree on it.
int ground_y(const Tile& tile, int x, int z);

// Once streets, poles and wires stand, some of which take the place of a shop's sign: hangs up those again elsewhere.
void mend_shop_signs(World& world, const Tile& tile, const built::Field& field);

}  // namespace real
