// The grid as a file, for the voxel engine that will use these cities later. All numbers are little-endian:
//   "MCWG", u32 version, i32 x3 origin section, u32 x3 size in sections,
//   u32 state count, then each state as u16 length and its text,
//   then every section (y fastest, then x, then z) as u16 count, u16 state pairs that cover its 4096 cells,
//   then, since version 2, u32 count of signs, banners and books, each as i32 x3 place (in blocks, in the world), u8 kind:
//     1 sign: front, then back: u8 ink colour, u8 glowing, 4 texts
//     2 banner: u8 count, then each pattern as its name and u8 colour
//     3 book: title, author, u8 count, then each page; no pages means no book
//   where every text is u16 length and UTF-8, and colours are numbered as in core/extras.hpp.
#pragma once

#include <filesystem>
#include <span>
#include <vector>

#include "core/extras.hpp"
#include "core/grid.hpp"
#include "core/palette.hpp"

struct SavedGrid {
    Palette palette;
    Grid grid;
    std::vector<PlacedExtra> extras;
};

// Both throw std::runtime_error, saying what went wrong, if the file cannot be used.
void save_grid(const std::filesystem::path& file, const Palette& palette, const Grid& grid, std::span<const PlacedExtra> extras = {});
SavedGrid load_grid(const std::filesystem::path& file);
