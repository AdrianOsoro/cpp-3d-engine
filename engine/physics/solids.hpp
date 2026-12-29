// What each number in a cell is to a body: whether it stops it, and which boxes of space it fills. The boxes are those of the
// looks, so what one sees is what one bumps into.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/looks.hpp"

namespace engine {

// Places of bodies are whole numbers of grains, 65536 to a metre. With whole numbers a body can touch a wall exactly, without
// a gap and without ever being a hair inside it, and it is so 300 km from the middle of the world as well.
using Grains = std::int64_t;
inline constexpr int kGrainBits = 16;
inline constexpr Grains kGrains = Grains{1} << kGrainBits;

enum class Feel : std::uint8_t {
    solid,
    passable,   // grass, a sign: seen, but no obstacle
    climbable,  // a ladder
    liquid,
};

struct SolidBox {
    std::array<std::int32_t, 3> low, high;  // in grains from the cell's corner
};

class SolidTable {
public:
    // looks[id] and feels[id] belong to the cells that hold id. Cells that look empty stop nobody, whatever they feel like.
    SolidTable(std::span<const Look> looks, std::span<const Feel> feels);

    // Land that is not loaded is solid, so nobody falls out of the world. So is a number that the table does not know.
    Feel feel(CellId id) const { return kinds_[id].feel; }
    bool stops(CellId id) const { return kinds_[id].feel == Feel::solid; }
    std::span<const SolidBox> boxes(CellId id) const { return {boxes_.data() + kinds_[id].first, kinds_[id].count}; }
    // How high a liquid stands in its cell. If there is more of it above, it fills the cell.
    std::int32_t liquid_top(CellId id) const { return boxes(id)[0].high[1]; }

private:
    struct Kind {
        std::uint32_t first = 0;
        std::uint16_t count = 1;
        Feel feel = Feel::solid;
    };
    std::vector<Kind> kinds_;  // for all 65536 numbers, so that no look-up needs a check
    std::vector<SolidBox> boxes_;
};

}  // namespace engine
