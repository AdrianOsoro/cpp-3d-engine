#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include "app/source.hpp"

struct ExploreOptions {
    std::string player;                         // follow this player...
    std::optional<std::pair<int, int>> around;  // ...or build round this region instead
    int reach = 1;    // how many regions to keep finished in every direction
    bool keep = false;  // leave finished regions alone, even if this program would now build them differently
    // When a finished region is built again, send only the chunks that differ. What players changed in the others then stays;
    // without this, building a region again removes it everywhere.
    bool changes_only = false;
    bool outwards = false;  // while nothing is missing near the player, build on from the middle of the world, ring by ring
    std::filesystem::path folder = {};  // the world's own folder on this computer: remembers there what is built, and measures it
    double most_gigabytes = 100;   // stop building outwards when the world takes this much; near a player it goes on
    double least_free = 50;        // stop building anything when the disk has less left, also in gigabytes (1000^3 bytes)
    bool then_stop = false;  // end when there is nothing left to do, instead of waiting for the player to travel
    int most = 0;     // stop after this many regions; 0 goes on for ever
};

// Builds a world region by region, nearest first, wherever the player goes. Regions that are up to date
// are recognised in the world itself, so it can be stopped and started again at any time. While it follows a player it
// waits for a server that is not there, and carries on when it comes back. Regions that an older version of
// this program built differently are built again, which also removes what players changed there. Regions that the
// source has no data for are named once, and built as soon as the data is there.
void explore(const Source& source, const ExploreOptions& options);
