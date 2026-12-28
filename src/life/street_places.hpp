// Where people of the real map work, eat, sell and play music: behind the counters that were built, at the tables of cafes,
// on the footpath before them, in squares and on benches. Worked out once for a region from its tile and finished blocks.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "life/network.hpp"
#include "life/orders.hpp"
#include "life/real_walks.hpp"

namespace real {
struct Tile;
struct Ground;
}

// A place to stand or to sit, and where one looks from there.
struct Stand {
    Spot at;
    float yaw = 0;
};

enum class Trade : std::uint8_t { cafe, restaurant, bar, shop, supermarket };

// Free ground where some animal belongs: columns that hang together, with the height of its feet.
struct Haunt {
    enum class Sort : std::uint8_t { pigeons, gulls, magpies, dog, cat, possum };
    Sort sort{};
    Spot at;
    std::vector<Spot> cells;
};

struct WorkPlan {
    // Whatever has a till. Everyone in it stays on its floor.
    struct Shop {
        Trade trade = Trade::shop;
        Stand till;                              // behind the counter
        Stand before;                            // the customer who is being served
        double y = 0;
        std::vector<std::pair<int, int>> floor;  // columns that hang together, sorted; `before` is one of them
        std::vector<Stand> seats;                // on the built chairs
    };
    // A table that is put out on the footpath, with a chair at either end.
    struct Table {
        Stand at;                                // yaw: along the wall
        Trade trade = Trade::cafe;
        bool parasol = false;
    };
    // A van or a stall. Customers wait in a line, and eat a few steps away.
    struct Pitch {
        Stand at;                                // its middle; it sells to the side where yaw points
        int kind = 0;                            // which of the vendors in street_models.hpp
        std::vector<Stand> line, eating;         // the first in line is being served
    };
    struct Music {
        Stand at;
        std::vector<Stand> listeners;
    };
    std::vector<Shop> shops;
    std::vector<Table> tables;
    std::vector<Pitch> pitches;
    std::vector<Music> music;
    std::vector<Stand> benches;
    std::vector<Haunt> haunts;
    std::vector<Spot> grazes;  // where the line of a footpath leads over a corner of the road
    double busy_at(double x, double z) const;    // 0 quiet, 1 the middle of town
    std::vector<std::pair<Spot, double>> bustle; // shops, stops and stations, by weight
};

// Takes the ground under vans, stalls and listeners out of the squares of `walks`, so that nobody strolls through them.
WorkPlan plan_work(const real::Tile& tile, const real::Ground& ground, const World& built, WalkPlan& walks);
