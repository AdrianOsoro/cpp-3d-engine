// Open ground where people stroll about: squares, parks, markets, the yards between houses. The ground is asked for
// once, cell by cell; after that everyone's way across it is found here and costs the server nothing.
#pragma once

#include <optional>
#include <vector>

#include "core/noise.hpp"
#include "life/network.hpp"
#include "life/orders.hpp"

class Commons {
public:
    // From one corner, so many blocks wide and deep; `y` is about where feet are.
    Commons(int x0, int z0, int width, int depth, int y);

    int size() const { return width_ * depth_; }
    GroundQuestion question(int cell) const;
    // `road`: people may cross there, but not linger.
    void hear(int cell, const Ground& ground, bool road);
    // When every cell is known: finds the largest piece of open ground.
    void finish();

    const std::vector<int>& open() const { return open_; }  // cells to linger on
    Spot place(int cell) const;
    // A way between two cells that keeps clear of everything; nothing if there is none.
    std::optional<Path> way(int from, int to) const;
    int cell_at(const Spot& at) const;  // -1 outside

private:
    struct Cell {
        float height = 0;
        bool free = false, sky = false, road = false;
        bool main = false;  // part of the largest piece
    };
    bool can_step(int from, int to) const;
    bool straight(const Spot& a, const Spot& b) const;

    int x0_, z0_, width_, depth_, y_;
    std::vector<Cell> cells_;
    std::vector<int> open_;
};
