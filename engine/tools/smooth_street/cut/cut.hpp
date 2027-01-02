// Cuts the street out of the files in data/: the City of Melbourne's (CC BY 4.0) and OpenStreetMap's (ODbL).
#pragma once

#include <filesystem>

#include "engine/tools/smooth_street/map_cut.hpp"

namespace street {

// `data` has city/ and osm/. Takes some seconds. Throws std::runtime_error if a file is missing or damaged.
MapCut cut_out(const std::filesystem::path& data);

// Parts of it: each adds what is in its files.
void cut_city(const std::filesystem::path& folder, MapCut& to);
void cut_map(const std::filesystem::path& file, MapCut& to);

Point place_of(double lon, double lat);

}  // namespace street
