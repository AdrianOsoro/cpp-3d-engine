#pragma once

#include <cstddef>

#include "core/grid.hpp"
#include "core/palette.hpp"
#include "net/bridge.hpp"
#include "net/per_chunk.hpp"

enum class EmptySections {
    skip,   // the area is known to be empty already
    clear,  // remove whatever an earlier build left there
};

// Sends the palette and every section, chunk by chunk from the bottom up, and waits until all are placed.
BuildResult send_grid(Bridge& bridge, const Palette& palette, const Grid& grid, EmptySections empty);

// Reads the whole area back from the world and returns how many cells differ from the grid. Prints the commonest kinds.
// `by_chunk`, if given, gets the number for each chunk that has any, by its x and z.
std::size_t count_differences(Bridge& bridge, const Palette& palette, const Grid& grid, PerChunk* by_chunk = nullptr);
