// How a hull grows round a cloud of points. Only for the files that make hulls.
//
// The points lie on a grid of whole numbers, so fine that a float of the largest coordinate has sixteen steps in it. So whether a point lies above, in or
// below a plane is known for certain, and no rounding can ever give a hull with a hole or a fold.
#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine::rigid::hulls {

struct Spot {  // at most 2^28 from the origin in each direction
    std::int64_t x = 0, y = 0, z = 0;
    friend constexpr auto operator<=>(const Spot&, const Spot&) = default;
    friend constexpr Spot operator-(Spot a, Spot b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
};
constexpr Spot cross(Spot a, Spot b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Spread {  // in double, for lengths and directions
    double x = 0, y = 0, z = 0;
    friend constexpr Spread operator+(Spread a, Spread b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend constexpr Spread operator-(Spread a, Spread b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend constexpr Spread operator*(Spread a, double by) { return {a.x * by, a.y * by, a.z * by}; }
};
constexpr double dot(Spread a, Spread b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Spread cross(Spread a, Spread b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
constexpr Spread spread(Spot a) { return {static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.z)}; }
double length(Spread a);

struct Triangle {
    std::array<int, 3> corner{};  // anticlockwise as seen from outside
    std::array<int, 3> beside{};  // the triangle beyond the edge from corner i to the next
    Spot out;                     // leads out, twice as long as the area is large; exact
};
// How far a point is above the plane of a triangle, in steps of the grid. Its sign is exact, and 0 is exactly in the plane.
double above(std::span<const Spot> points, const Triangle& triangle, int point);

// The points of a cloud, sorted and each once: so their order and how often each was given make no difference.
struct Cloud {
    std::vector<Spot> at;
    double step = 1;   // metres
    double most = 0;   // the largest coordinate, metres
};
Cloud cloud_of(std::span<const Vec3> points);

// Four points that lie far apart, and how far: the second from the first, the third from the line through them, the fourth from the plane of all three.
struct Start {
    std::array<int, 4> corner{};
    double length = 0, width = 0, height = 0;  // steps of the grid
};
Start start_of(std::span<const Spot> points);

// The hull round the points: a closed surface of triangles. It takes again and again the point that lies farthest outside, until none is farther above a
// triangle than `least`, or until it has `most` corners. `start.height` must not be 0.
struct Grown {
    std::vector<Triangle> triangles;
    bool stopped = false;  // at `most` corners, with points still outside
};
Grown grow(std::span<const Spot> points, const Start& start, double least, int most);

}  // namespace engine::rigid::hulls
