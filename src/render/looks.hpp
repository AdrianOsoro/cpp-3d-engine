// How each block state looks to the renderer: colour, shape, and whether light passes through.
#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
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
};

// config/block_colours.txt: a block and the colours of its top and its sides on each line. A line that says something else
// costs only itself, and `trouble` tells of it. Throws std::runtime_error if there is no such file, or no colour in it.
struct ColourTable {
    ColourTable() = default;
    explicit ColourTable(const std::filesystem::path& path);
    std::unordered_map<std::string, std::pair<Colour, Colour>> of;  // top and side, in linear light
    std::set<std::string> missing;                                  // reported already
    std::string trouble;                                            // a sentence for whoever made the table to report, or empty
    std::optional<Colour> others;                                   // for all blocks that are not in `of`, without a word
};

// Blocks missing in the table are drawn magenta, and each is reported once.
std::vector<Look> looks_of(const Palette& palette, ColourTable& colours);
std::vector<Look> looks_of(const Palette& palette, const std::filesystem::path& colours);
