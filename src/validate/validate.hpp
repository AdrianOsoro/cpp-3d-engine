// The automatic checks of SPEC.md section 9, run on the finished grid.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"

struct Problem {
    std::string check;  // which rule was broken
    int x, y, z;
    std::string detail;
};

// What was meant to stand where, so that the checks need not guess it from blocks.
struct Layout {
    struct Building {
        int x0, z0, x1, z1, y;  // in the world, both ends included; y is the ground floor
    };
    std::vector<Building> buildings;
    // Maps use coordinates within the region; 1 means yes.
    Map<unsigned char> rooms;       // rooms here must be reachable and lit
    Map<unsigned char> walls;       // walls here must not be flat
    Map<unsigned char> roads;       // no building may stand here
    Map<int> ground;
    std::vector<Vec3> starts;       // where people come from, in the world
    std::vector<PlaceNote> places;  // where they must be able to get to
};
Layout layout_of(const CityPlan& plan);
// From the builders' notes. Without any road in them, people start from `start`.
Layout layout_of(const World& world, std::optional<Vec3> start);

// A piece that nothing in its own region holds up, but that touches the border, so the next region may hold it.
struct EdgePiece {
    Problem problem;
    std::vector<Vec3> at_edge;
};

// Floating pieces, overlapping buildings, places out of reach, flat walls and unconnected blocks.
// Pieces at the border count as floating, unless `edge_pieces` is there to take them.
std::vector<Problem> find_problems(const World& world, const Layout& layout, std::vector<EdgePiece>* edge_pieces = nullptr);
std::vector<Problem> find_problems(const World& world, const CityPlan& plan);

// What a player can stand on and walk through. Shared with the tests.
class Walker {
public:
    explicit Walker(const World& world);
    // Marks everywhere that can be reached on foot (climbing one block, dropping three, using ladders and doors).
    void explore_from(int x, int y, int z);
    bool reached(int x, int y, int z) const;     // standing with feet anywhere inside this block
    bool can_stand(int x, int half, int z) const;  // heights here count half blocks from bottom_y
    bool reached_half(int x, int half, int z) const;

private:
    bool filled(int x, int half, int z) const;
    bool free_between(int x, int z, int from, int to) const;
    bool climbable(int x, int half, int z) const;
    std::size_t index(int x, int half, int z) const;

    const World& world_;
    std::vector<unsigned char> shape_;  // per block state
    std::vector<bool> visited_;
};
