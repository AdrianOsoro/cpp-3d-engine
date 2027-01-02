// Flat shapes on the map. An outline goes anticlockwise as one sees it on a map with the north above, so its inside lies to the left of whoever walks along it.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/tools/smooth_street/map_cut.hpp"

namespace street {

double area_of(std::span<const Point> outline);  // above 0 for an outline that goes round as it should
// Without points that lie on each other or on a straight line between others, and the right way round. Empty: nothing is left of it.
Line tidy(Line outline, double nearer = 0.03);
bool is_in(std::span<const Point> outline, Point at);
double distance_to_line(std::span<const Point> line, bool closed, Point at);
double signed_distance(std::span<const Point> outline, Point at);  // below 0 inside
Point middle_of(std::span<const Point> outline);

// Cut into triangles, by numbers of the points: first those of the outline, then those of each hole, one after another. The outline is tidy and the holes go round the other way,
// or the same way: that is mended here. Triangles go round as the outline does. Nothing comes back if it crosses itself so badly that it cannot be cut.
std::vector<std::array<std::uint32_t, 3>> triangles_of(std::span<const Point> outline, std::span<const Line> holes = {});

inline Point operator+(Point a, Point b) { return {a.x + b.x, a.z + b.z}; }
inline Point operator-(Point a, Point b) { return {a.x - b.x, a.z - b.z}; }
inline Point operator*(Point a, double by) { return {a.x * by, a.z * by}; }
inline double dot(Point a, Point b) { return a.x * b.x + a.z * b.z; }
double length(Point a);
Point unit(Point a);
inline Point right_of(Point way) { return {-way.z, way.x}; }  // to the right of whoever walks that way

// The two directions of this part of the city: Flinders Street to the east, and Swanston Street to the south.
inline constexpr Point kAlongFlinders{0.9380, -0.3466}, kAlongSwanston{0.3466, 0.9380};
// So many metres from the crossing along each of them: most houses stand square to these.
inline Point in_grid(double along_flinders, double along_swanston) { return kAlongFlinders * along_flinders + kAlongSwanston * along_swanston; }

}  // namespace street
