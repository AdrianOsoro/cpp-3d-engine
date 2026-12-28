// What a region looks like along its four edges, kept after the region itself is gone, so that neighbours can be compared
// without holding both in memory.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "validate/scene.hpp"

struct Border {
    enum Cell : std::uint8_t { kSolid = 1, kOpen = 2, kFluid = 4, kSpreads = 8 };
    struct Edge {
        std::vector<std::uint8_t> cells;                // region_size columns of the outermost row, bottom to top
        std::array<int, region_size> ground{}, inner{};  // height of the land, and one row further in
        std::array<int, region_size> water{};           // height of the water surface, 0 for none
        std::array<std::string, region_size> surface;   // the family of the top block: grass, sand, snow, rock, or empty
        std::vector<RoadNote> roads;
    };
    int region_x = 0, region_z = 0;
    std::array<Edge, 4> edges;  // in the order of Dir; columns count from the west or the north
    std::vector<EdgePiece> pieces;
    bool reports_roads = false;  // whether its builders noted any road at all
};

Border border_of(const Scene& scene, std::vector<EdgePiece> pieces);

// Compares a region with its neighbour to the east or south. Problems lie on the first region's side.
void check_border(const Border& region, const Border& neighbour, Dir towards, std::vector<Problem>& out);

// Pieces that touch a border and that no neighbour holds up either. Neighbours that are not in the map are given the
// benefit of the doubt.
using Borders = std::map<std::pair<int, int>, Border>;
std::map<std::pair<int, int>, std::vector<Problem>> loose_edge_pieces(const Borders& borders);
