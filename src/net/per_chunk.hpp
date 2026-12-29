#pragma once

#include <cstddef>
#include <map>
#include <utility>

// How many of something there are in each chunk, by the chunk's x and z.
using PerChunk = std::map<std::pair<int, int>, std::size_t>;
