// Cuts small places out of a big map file, so that a test of them need not hold a whole country.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "real/geo.hpp"
#include "real/shapes.hpp"

namespace real {

// Writes to `out` everything within `radius` metres of the places. A way with one point there is kept whole, and so is an outline
// of several ways. The coast inside `round` (longitude and minus latitude) and the border of `state` are kept everywhere, for
// they say what is sea and which regions belong to the state.
void cut_map(const std::filesystem::path& in, const std::filesystem::path& out, const std::vector<Degrees>& places, double radius, const Line& round, const std::string& state);

}  // namespace real
