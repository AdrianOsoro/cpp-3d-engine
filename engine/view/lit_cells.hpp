// The light that spreads from cell to cell (voxel/cell_light.hpp), as painters get it: for a box round the eye, a section at a time.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/maths.hpp"
#include "engine/view/camera.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

class CellLight;

// Four bytes for each cell, x fastest, then y, then z, as a graphics card wants a picture with depth: the sky's level and that of what
// glows, both 0 to 255 and 0 where the cell is closed; whether it is open, 0 or 255; nothing. A mean of neighbours, divided by the
// mean of the third, is then the mean of the open ones alone, and walls darken nothing.
using LitTexels = std::array<std::uint8_t, 4 * kSectionCells>;

struct LitSection {
    Int3 at;
    const LitTexels* texels = nullptr;
};

struct LitCellsNews {
    Int3 low{}, sections{};  // the box, each side a power of two; 0: there is none, and the sky reaches everything
    Vec3 glow{};             // the light of a cell with the highest level
    std::span<const LitSection> changed;  // all others in the box are as they were last time
};

// Fills `texels` with all that has changed in `light` and says so. They have to stay until the painter has taken the news.
LitCellsNews news_of(CellLight& light, Vec3 glow, std::vector<LitTexels>& texels, std::vector<LitSection>& changed);

// What reaches a point of what lies around it.
struct Reaches {
    float sky = 1;  // its share
    Vec3 glow{};
};

// The same as shaders/cell_light.glsl, for painting without a card.
class LitCells {
public:
    static constexpr float kDark = 16, kFades = 8;  // cells at the edges of the box whose light may come from beyond it, and then so many over which it counts more and more

    void take(const LitCellsNews& news);
    // `outward`: where the face at this point looks.
    Reaches at(Place point, Vec3 outward) const;

private:
    std::size_t place(Int3 cell) const;
    std::array<float, 3> level_at(Vec3 in_box) const;  // of the sky, of what glows, and how much of what is round it is open, all up to 1

    Int3 low_{}, cells_{};
    Vec3 glow_{};
    std::vector<std::array<std::uint8_t, 4>> texels_;  // where one lies depends only on its place in the world
};

}  // namespace engine
