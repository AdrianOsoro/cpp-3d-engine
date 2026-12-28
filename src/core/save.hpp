// The grid as a file, for the voxel engine that will use these cities later. All numbers are little-endian:
//   "MCWG", u32 version, i32 x3 origin section, u32 x3 size in sections,
//   u32 state count, then each state as u16 length and its text,
//   then every section (y fastest, then x, then z) as u16 count, u16 state pairs that cover its 4096 cells.
#pragma once

#include <filesystem>

#include "core/grid.hpp"
#include "core/palette.hpp"

struct SavedGrid {
    Palette palette;
    Grid grid;
};

// Both throw std::runtime_error, saying what went wrong, if the file cannot be used.
void save_grid(const std::filesystem::path& file, const Palette& palette, const Grid& grid);
SavedGrid load_grid(const std::filesystem::path& file);
