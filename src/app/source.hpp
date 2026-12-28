#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/world.hpp"
#include "country/arrival.hpp"

// Where the regions of a world come from: invented from a number, or the real Victoria from map data.
struct Source {
    using Region = std::pair<int, int>;

    // What this region needs and does not have, in words; empty if it can be made. Asked often, so it must be quick.
    std::function<std::string(Region)> missing;
    std::function<std::unique_ptr<World>(Region)> make;
    std::function<std::string(Region)> kind;  // in a word or two, for people
    // Where players who log in shall stand once this region is finished, if that is to change.
    std::function<std::optional<Arrival>(const World&)> arrival;
    double home_x = 0, home_z = 0;  // built round this place while the player is not in the game
};

Source invented_source(std::uint64_t seed);
// Reads a tile for each region from the folder.
Source victoria_source(const std::filesystem::path& tiles);
