// Corners get less light from the sky than open places ("ambient occlusion"). Which cells keep it away is one bit for each cell
// of a section and of the ring of cells round it, as far as there are faces near; the rest is worked out for each point of the picture: here for the software
// painter, and in corners.glsl on the graphics card, which must do the same.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/voxel/looks.hpp"

namespace engine {

class ShadingCells {
public:
    static constexpr int kEdge = kSectionEdge + 2;     // from -1 to 32
    static constexpr std::size_t kLayer = 40;          // words for each y: 34 rows of 34 bits, rounded up to 160 bytes

    ShadingCells() = default;                          // nothing shades
    ShadingCells(int low, int high) : low_(low), words_(static_cast<std::size_t>(high - low + 1) * kLayer) {}  // for these y

    // `row` has a bit for each cell along x, the lowest for x = -1.
    void set_row(int y, int z, std::uint64_t row);
    // Nothing shades above and below what is kept.
    bool at(Int3 cell) const {
        const auto layer = static_cast<std::size_t>(cell.y - low_);  // very large if it lies below
        const auto bit = static_cast<std::size_t>((cell.z + 1) * kEdge + cell.x + 1);
        return layer < words_.size() / kLayer && (words_[layer * kLayer + bit / 32] >> bit % 32 & 1) != 0;
    }
    int low() const { return low_; }
    std::span<const std::uint32_t> words() const { return words_; }
    friend bool operator==(const ShadingCells&, const ShadingCells&) = default;

private:
    int low_ = 0;
    std::vector<std::uint32_t> words_;
};

// How many of the three cells in front of a face that touch one of its corners are filled: two beside the face, `a` and `b`, and
// one diagonal. If both beside it are, nobody can see the third, so that is as dark as all three.
constexpr int corner_shade(bool a, bool b, bool diagonal) { return a && b ? 3 : a + b + diagonal; }

// How much of the sky's light reaches a point on a face, 1 in the open. `at` counts in cells from the section's corner. Each
// corner of the cell's face has its shade, and between them it fades as the shade of a wall does.
float open_to_sky(const ShadingCells& cells, Side side, Vec3 at);

// How much light arrives in the end, for red, green and blue: what hides the sky throws some light back itself, the more the paler
// it is. `colour` is the part of the light that the material throws back. Where the numbers come from is told in light.glsl.
Vec3 with_light_thrown_back(float open, Vec3 colour);

}  // namespace engine
