// A picture on a surface, read at one point. The smaller pictures that the card needs for what is far away are not used: so many paths meet a pixel that they are
// their mean.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/view/relief.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace engine::still {

class KeptPicture {
public:
    // All throw std::invalid_argument if it does not fit, see must_fit() of each.
    explicit KeptPicture(const Image& colours);
    explicit KeptPicture(const Relief& relief);
    explicit KeptPicture(const NumberImage& numbers);

    enum class Kind : std::uint8_t { colours, relief, numbers };
    Kind kind() const { return kind_; }
    // Mixed from the four points round that place; 0 to 1 is once across it. Colours are turned into light first, all else is a byte divided by 255.
    std::array<float, 4> at(float right, float down, PictureEdge across = PictureEdge::repeats, PictureEdge along = PictureEdge::repeats) const;
    std::array<float, 3> mean() const { return mean_; }  // of colours, as light

private:
    Kind kind_;
    int width_, height_;
    std::vector<std::uint8_t> bytes_;
    std::array<float, 3> mean_{1, 1, 1};
};

}  // namespace engine::still
