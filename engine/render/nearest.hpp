// How far a point is from the nearest of many triangles: what tells how much one surface differs from another.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/render/exact.hpp"

namespace engine {

struct NearOnTriangle {
    double squared = 0;                // the square of how far it is
    std::array<double, 3> shares{};    // where that is: so much of each corner, together 1
};
NearOnTriangle near_on(Exact3 point, Exact3 a, Exact3 b, Exact3 c);  // also if the triangle is a line or a point

// Trees of boxes over triangles that are put in order along a curve through space (Morton's), so that they are made in little more time than it takes to sort. Triangles of
// about the same size share a tree: a few large ones among small ones would make every box large, and a question a hundred times as slow.
class NearestTriangle {
public:
    explicit NearestTriangle(std::span<const Exact3> corners);  // three each
    // The square of how far it is to the nearest, or `most` if none is nearer than that. As soon as it is sure to be no more than `enough` it may say anything up to that.
    double squared(Exact3 from, double most, double enough = 0) const;

private:
    struct Box {
        Exact3 low, high;
    };
    struct Tree {
        std::size_t first = 0, end = 0;  // of corners_, in the order of the curve
        std::size_t boxes = 0;           // where its boxes begin. Number i has those of 2i and 2i+1 in it, and the last `leaves` are of a few triangles each
        std::size_t leaves = 0;
    };
    void plant(Tree tree);
    double squared(const Tree& tree, Exact3 from, double most, double enough) const;

    std::vector<Exact3> corners_;
    std::vector<Box> boxes_;
    std::vector<Tree> trees_;  // that of the largest triangles first
};

}  // namespace engine
