// The automatic checks of SPEC.md section 9, run on the finished grid.
#pragma once

#include <string>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"

struct Problem {
    std::string check;  // which rule was broken
    int x, y, z;
    std::string detail;
};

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
