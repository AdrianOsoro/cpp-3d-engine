#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

struct ExploreOptions {
    std::string player;                         // follow this player...
    std::optional<std::pair<int, int>> around;  // ...or build round this region instead
    int reach = 1;    // how many regions to keep finished in every direction
    bool keep = false;  // leave finished regions alone, even if this program would now build them differently
    int most = 0;     // stop after this many regions; 0 goes on for ever
};

// Builds the endless world region by region, nearest first, wherever the player goes. Regions that are up to date
// are recognised in the world itself, so it can be stopped and started again at any time. While it follows a player it
// waits for a server that is not there, and carries on when it comes back. Regions that an older version of
// this program built differently are built again, which also removes what players changed there.
void explore(std::uint64_t seed, const ExploreOptions& options);
