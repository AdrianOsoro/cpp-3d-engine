// How each block state looks to the renderer: colour, shape, and whether light passes through.
#pragma once

#include <array>
#include <filesystem>
#include <vector>

#include "core/palette.hpp"

struct Colour {
    float r = 0, g = 0, b = 0;
    friend Colour operator*(Colour c, float f) { return {c.r * f, c.g * f, c.b * f}; }
    friend Colour operator*(Colour a, Colour b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
    friend Colour operator+(Colour a, Colour b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
};

struct Aabb {
    std::array<float, 3> low;
    std::array<float, 3> high;
};

struct Look {
    Colour top{1, 0, 1};
    Colour side{1, 0, 1};
    float opacity = 1;  // below 1 the ray is tinted and carries on
    bool empty = false;
    bool glows = false;
    bool full = true;           // fills its cell, so `boxes` is unused
    std::vector<Aabb> boxes;
    // Signs: the side with the front text (a Dir, or -1 for no sign), and where the board lies in its cell.
    int writing = -1;
    float board_low = 0, board_high = 1;
};

// Colours come from config/block_colours.txt. Blocks missing there are drawn magenta, and reported.
std::vector<Look> looks_of(const Palette& palette, const std::filesystem::path& colours);
