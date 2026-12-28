#pragma once

#include <cstdint>
#include <utility>

struct CheckOptions {
    std::pair<int, int> around{0, 0};
    int reach = 0;          // how many regions to check in every direction
    int memory = 1600;      // megabytes the regions being checked may take together
    int jobs = 0;           // regions checked side by side; 0 lets the memory and the processor decide
    int list = 0;           // places to print for each kind of fault; 0 chooses 12 for one region, 1 for more
    bool neighbours = true; // also build the regions next to a single one, to see whether they join
};

// Runs every automatic check on each region of the range. Returns how many faults there are.
int check_regions(std::uint64_t seed, const CheckOptions& options);
