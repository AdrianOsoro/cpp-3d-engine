// What a surface is made of: of a cell, of a box of a model, of a triangle. How it throws light back is in surface.hpp.
#pragma once

#include <cstdint>

namespace engine {

struct Material {
    float red = 1, green = 0, blue = 1;  // of linear light, so that light can be added up
    float opacity = 1;
    bool glows = false;
    float rough = 1;  // 0: a mirror, 1: dull. See surface.hpp
    float metal = 0;  // 1: metal
    std::uint8_t pattern = 0;  // which of the painter's patterns, counted from 1, and 0 for none. Only on cells of Layer::solid
    std::uint8_t water = 0;  // for cells of Layer::water: which of the painter's waters, counted from 1
    friend bool operator==(const Material&, const Material&) = default;
};

}  // namespace engine
