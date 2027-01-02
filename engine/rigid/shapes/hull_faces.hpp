// From a hull of triangles to one of faces with many corners. Only for the files that make hulls.
#pragma once

#include <span>
#include <vector>

#include "engine/rigid/shapes/hull_grow.hpp"

namespace engine::rigid::hulls {

struct Faceted {
    std::vector<Triangle> triangles;      // their numbers are those of the cloud's points
    std::vector<int> corners;             // those points that are corners, in order
    std::vector<std::vector<int>> faces;  // the corners of each, anticlockwise as seen from outside
    std::vector<Spread> out;              // of each face, length 1
    bool thinned = false;                 // `most` corners were not enough
};
// Triangles whose corners lie in one plane, or not farther from it than `flat` steps of the grid, become one face. Corners at which fewer than three faces then meet
// are none: they are taken out. `most` as in grow(). Without corners if nothing with a volume is left: then try a smaller `flat`.
Faceted faceted(std::span<const Spot> points, const Start& start, double flat, int most);

}  // namespace engine::rigid::hulls
