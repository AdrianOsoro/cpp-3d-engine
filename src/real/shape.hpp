// The outline of a building in block columns, whatever its angle: which columns are wall, which are inside, and where
// each piece of wall lies along its face, so that windows can be spaced along the wall.
#pragma once

#include <cstdint>
#include <vector>

#include "core/world.hpp"
#include "real/tile.hpp"

namespace real::built {

// The lowest height of the world's grid and the first above it.
inline int bottom_of(const World&) { return bottom_y; }
inline int top_of(const World&) { return top_y; }

enum class Cell : std::uint8_t { outside, inner, wall };

struct WallSpot {
    int x, z;
    int face;
    int i = 0;             // place along the face, 0 to count - 1; each number once
    Dir out = Dir::north;  // the axis nearest to the way the wall looks; the column there is outside
    double nx = 0, nz = 0; // the true way it looks
};
struct Face {
    int count = 0;
    double nx = 0, nz = 0; // of its longest edge
    bool courtyard = false, curved = false;
};

struct Shape {
    int x0 = 0, z0 = 0, w = 0, d = 0;
    std::vector<Cell> cells;
    std::vector<int> spot_of;     // index into walls, or -1
    std::vector<WallSpot> walls;  // ordered by face, then along it
    std::vector<Face> faces;
    std::vector<std::uint8_t> depth;  // steps to the outside, 1 for a wall; at most 255
    int area = 0;

    bool in_box(int x, int z) const { return x >= x0 && z >= z0 && x < x0 + w && z < z0 + d; }
    std::size_t at(int x, int z) const { return static_cast<std::size_t>(z - z0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x - x0); }
    Cell cell(int x, int z) const { return in_box(x, z) ? cells[at(x, z)] : Cell::outside; }
    bool inner(int x, int z) const { return cell(x, z) == Cell::inner; }
    int deep(int x, int z) const { return in_box(x, z) ? depth[at(x, z)] : 0; }
};

Shape shape_of(const Outline& outline);
bool holds(const Outline& outline, double x, double z);
double distance_to(const Line& ring, double x, double z);

// The straight frame a building was drawn in: u runs along its longest walls, v across; both from the middle of the box.
struct Frame {
    double cx = 0, cz = 0, ux = 1, uz = 0;
    double half_u = 0, half_v = 0;
    double u(double x, double z) const { return (x - cx) * ux + (z - cz) * uz; }
    double v(double x, double z) const { return -(x - cx) * uz + (z - cz) * ux; }
    double x(double along, double across) const { return cx + along * ux - across * uz; }
    double z(double along, double across) const { return cz + along * uz + across * ux; }
};
Frame frame_of(const Outline& outline);

}  // namespace real::built
