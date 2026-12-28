// Plain geometry on outlines and lines, in blocks.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "real/tile.hpp"

namespace real {

struct Box {
    double x0 = std::numeric_limits<double>::infinity(), z0 = x0, x1 = -x0, z1 = -x0;
    void take(Metres p) { x0 = std::min(x0, p.x), z0 = std::min(z0, p.z), x1 = std::max(x1, p.x), z1 = std::max(z1, p.z); }
    bool meets(const Box& o) const { return x0 <= o.x1 && o.x0 <= x1 && z0 <= o.z1 && o.z0 <= z1; }
    bool holds(Metres p) const { return p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1; }
    Box wider(double by) const { return {x0 - by, z0 - by, x1 + by, z1 + by}; }
};
Box box_of(const Line& line);
// The region with everything its tile holds round it.
Box tile_box(int region_x, int region_z);

double distance(Metres a, Metres b);
double distance_to_segment(Metres p, Metres a, Metres b);
double distance_to_line(Metres p, const Line& line);
double length_of(const Line& line);
// The place this far along the line.
Metres along(const Line& line, double way);
// Above 0 when the ring runs clockwise as seen on a map (z runs south).
double signed_area(const Line& ring);
double area_of(const Outline& outline);
Metres centre_of(const Line& ring);
bool inside(const Line& ring, Metres p);
bool inside(const Outline& outline, Metres p);
bool segment_meets(Metres a, Metres b, const Box& box);
// Does the line, or the area with its middle, reach into the box?
bool line_meets(const Line& line, const Box& box);
bool outline_meets(const Outline& outline, const Box& box);
// Cuts away what lies outside; the ring then runs along the box's edges there.
Line clip(const Line& ring, const Box& box);
// The strip this wide with the line in its middle.
Line strip(const Line& line, double width);
// Points spread evenly over the inside, at most about this many, at least one.
std::vector<Metres> samples(const Outline& outline, int most);

// Pieces of rings that share their end points, by the map's numbers. Closed rings come out without the repeated point;
// what does not close is counted in `open`.
struct Piece {
    std::vector<std::int64_t> nodes;
    Line points;
};
std::vector<Line> join_rings(std::vector<Piece> pieces, int& open);
// Pieces of coast joined to lines as long as possible, their direction kept. A closed one repeats its first point.
std::vector<Line> join_lines(std::vector<Piece> pieces);

// The sea within the box, given coast lines with the land on their left and the sea on their right. `all_sea` tells what an
// empty box is. A coast that ends inside the box is counted in `broken` and left out.
std::vector<Outline> sea_in(const std::vector<Line>& coasts, const Box& box, bool all_sea, int& broken);

// Whether a place lies in the sea, by the coast nearest to it. Beyond the end of a coast that is cut off nobody can tell.
enum class Side : std::uint8_t { land, sea, unknown };
Side side_of(const std::vector<Line>& coasts, Metres p);

// Finds things near a place.
class Finder {
public:
    void add(const Box& box, std::uint32_t thing);
    void finish();
    // Every thing whose cells meet the box, each once, in rising order.
    std::vector<std::uint32_t> near(const Box& box) const;
    std::vector<std::uint32_t> near(Metres p, double reach) const { return near({p.x - reach, p.z - reach, p.x + reach, p.z + reach}); }

private:
    std::vector<std::pair<std::uint64_t, std::uint32_t>> cells_;
};

}  // namespace real
